#include "ftp.h"
#include "system.h"
#include "xsdk/kernel.h"

#include "pipe.h"
#include "work.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "xsdk/log.h"
#include "xsdk/net.h"

#ifdef NOSSA_SWITCH
#include "../switch/rede.h"
// nome de jogo no cartão passa fácil de 60 letras
enum { PORT = 2121, PATH_MAX_ = 560, NAME_MAX_ = 255, JOIN_MAX = 500, LINE_MAX_ = 1024, BLOCK = 256 * 1024, MAX_CLIENTS = 8 };
#else
enum { PORT = 2121, PATH_MAX_ = 300, NAME_MAX_ = 60, JOIN_MAX = 220, LINE_MAX_ = 512, BLOCK = 256 * 1024 };
#endif

// o padrão do XAM são buffers de 16 KB; aqui o máximo que ele aceita
const XsdkNetworkLimits xsdk_network_limits = { .receive_kb = 63, .send_kb = 63 };

static char cfg_user[32], cfg_pass[32];
static volatile int shot_state; // 0 nada, 1 pedido, 2 ok, 3 falhou
static char run_name[64];
static volatile bool run_flag;
static volatile uint16_t key_mask;

uint16_t ftp_key_wanted(void)
{
	const uint16_t k = key_mask;
	if (k)
		key_mask = 0;
	return k;
}
bool ftp_shot_wanted(void) { return shot_state == 1; }
void ftp_shot_done(bool ok) { shot_state = ok ? 2 : 3; }
const char *ftp_run_wanted(void)
{
	if (!run_flag)
		return NULL;
	run_flag = false;
	return run_name;
}

static void reply(int fd, const char *format, ...)
{
	char line[PATH_MAX_ > 300 ? PATH_MAX_ + 40 : 256];
	va_list args;
	va_start(args, format);
	int n = vsnprintf(line, sizeof line - 2, format, args);
	va_end(args);
	if (n > (int)sizeof line - 3)
		n = sizeof line - 3;
	memcpy(line + n, "\r\n", 2);
	send(fd, line, n + 2, 0);
}

static void set_timeout(int fd, int seconds)
{
	const struct timeval t = { .tv_sec = seconds };
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
}

static int listen_on(int port)
{
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		return -1;
	const int reuse = 1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
	struct sockaddr_in a = { 0 };
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t)port);
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(fd, 1) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

// Só nomes soltos: nada de subpasta, unidade ou "..".
static bool safe_path(const char *name, char *path)
{
	if (!name[0] || name[0] == '.' || strpbrk(name, "/\\:") || strlen(name) > 60)
		return false;
	snprintf(path, PATH_MAX_, "game:\\%s", name);
	return true;
}

// Junta a pasta atual da sessão com o pedido. O resultado ("" = raiz) nunca sobe nem troca de unidade.
static bool join(const char *cwd, const char *arg, char *out)
{
	char all[PATH_MAX_ * 2];
	snprintf(all, sizeof all, "%s/%s", arg[0] == '/' ? "" : cwd, arg);
	size_t used = 0;
	out[0] = 0;
	for (char *p = all; *p;) {
		const size_t n = strcspn(p, "/");
		if (n) {
			if ((n == 1 && p[0] == '.') || (n == 2 && !memcmp(p, "..", 2)) || n > NAME_MAX_ || memchr(p, '\\', n) ||
				memchr(p, ':', n) || used + n + 2 >= JOIN_MAX)
				return false;
			if (used)
				out[used++] = '/';
			memcpy(out + used, p, n);
			used += n;
			out[used] = 0;
		}
		p += n;
		if (*p)
			p++;
	}
	return true;
}

#ifdef NOSSA_DEBUG
// "Hdd" e "Usb" são a raiz do HD e do pendrive, para instalar plugins e editar o launch.ini.
static bool drive_path(const char *v, char *path)
{
	const char *drive = !strncasecmp(v, "Hdd", 3) ? "hdd:" : !strncasecmp(v, "Usb", 3) ? "usb:" : NULL;
	if (!drive || (v[3] && v[3] != '/'))
		return false;
	snprintf(path, PATH_MAX_, "%s\\%s", drive, v[3] ? v + 4 : "");
	for (char *c = path; *c; c++)
		if (*c == '/')
			*c = '\\';
	return true;
}

static bool is_drive_root(const char *v)
{
	return !strcasecmp(v, "Hdd") || !strcasecmp(v, "Usb");
}
#else
#define drive_path(v, path) false
#define is_drive_root(v) false
#endif

#ifdef NOSSA_SWITCH
// A raiz é o cartão SD, todo ele.
static bool may_folder(const char *v) { return v[0]; }
static bool real_path(const char *v, char *path)
{
	snprintf(path, PATH_MAX_, "hdd:\\%s", v);
	for (char *c = path; *c; c++)
		if (*c == '/')
			*c = '\\';
	return v[0];
}
#else
// loja/... é a pasta das capas da Loja, ao lado da dash
static bool shop_path(const char *v) { return !strncasecmp(v, "loja", 4) && (!v[4] || v[4] == '/'); }

// Caminho virtual para o do console: Games/... vai para o HD; o resto, as capas da Loja e os arquivos soltos da pasta da dash.
static bool real_path(const char *v, char *path)
{
	if (shop_path(v)) {
		snprintf(path, PATH_MAX_, "game:\\%s", v);
		for (char *c = path; *c; c++)
			if (*c == '/')
				*c = '\\';
		return true;
	}
	if (!strcasecmp(v, "Games")) {
		snprintf(path, PATH_MAX_, "hdd:\\Games");
		return true;
	}
	if (!strncasecmp(v, "Games/", 6)) {
		snprintf(path, PATH_MAX_, "hdd:\\Games\\%s", v + 6);
		for (char *c = path; *c; c++)
			if (*c == '/')
				*c = '\\';
		return true;
	}
	if (drive_path(v, path))
		return true;
	return safe_path(v, path);
}

// só dentro de Games e em loja (e, na depuração, de Hdd e Usb)
static bool may_folder(const char *v)
{
	return !strncasecmp(v, "Games/", 6) || shop_path(v) || (is_drive_root("Hdd") && (!strncasecmp(v, "Hdd/", 4) || !strncasecmp(v, "Usb/", 4)));
}
#endif

static void send_line(int data, bool names_only, bool folder, long long size, const char *name)
{
	char line[PATH_MAX_ + 64];
	const int n = names_only ? snprintf(line, sizeof line, "%s\r\n", name)
				 : snprintf(line, sizeof line, "%crw-rw-rw- 1 x x %lld Jan 01 2026 %s\r\n", folder ? 'd' : '-',
					   size, name);
	send(data, line, n, 0);
}

static void send_list(int data, const char *v, bool names_only)
{
#ifdef NOSSA_SWITCH
	char base[PATH_MAX_] = "hdd:\\";
#else
	char base[PATH_MAX_] = "game:\\";
#endif
	if (v[0] && !real_path(v, base))
		return;
#ifndef NOSSA_SWITCH
	if (!v[0]) {
		send_line(data, names_only, true, 0, "Games");
#ifdef NOSSA_DEBUG
		send_line(data, names_only, true, 0, "Hdd");
		send_line(data, names_only, true, 0, "Usb");
#endif
	}
#endif
	DIR *dir = opendir(base);
	if (!dir)
		return;
	struct dirent *e;
	while ((e = readdir(dir)) != NULL) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		char path[PATH_MAX_ * 2];
		snprintf(path, sizeof path, "%s%s%s", base, base[strlen(base) - 1] == '\\' ? "" : "\\", e->d_name);
		struct stat st = { 0 };
		stat(path, &st);
		send_line(data, names_only, S_ISDIR(st.st_mode), (long long)st.st_size, e->d_name);
	}
	closedir(dir);
}

static int from_socket(void *context, uint8_t *to, size_t room)
{
	// 0 é o fim normal; negativo (queda ou tempo esgotado) faz o envio falhar
	return recv(*(int *)context, to, room, 0);
}

// Um "lote" junta todos os arquivos recebidos em seguida; 15 s parado começa outro.
// Em KB e 32 bits: a thread de desenho lê sem risco de pegar o número pela metade.
static volatile uint32_t batch_kb, batch_total_kb, batch_files, batch_began, batch_last;
static volatile bool moving;
static uint32_t odd_bytes;

static uint32_t seconds_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint32_t)now.tv_sec;
}

static void batch_reset(void)
{
	batch_kb = batch_total_kb = batch_files = 0;
	batch_began = batch_last = seconds_now();
	odd_bytes = 0;
}

static void count_bytes(size_t size)
{
	odd_bytes += (uint32_t)size;
	batch_kb += odd_bytes / 1024;
	odd_bytes %= 1024;
	batch_last = seconds_now();
}

bool ftp_progress(FtpProgress *out)
{
	out->done_kb = batch_kb;
	// um total já ultrapassado era de outro envio: melhor não mostrar porcentagem
	out->total_kb = batch_kb <= batch_total_kb ? batch_total_kb : 0;
	out->files = batch_files;
	const uint32_t spent = batch_last - batch_began;
	out->kb_per_second = spent ? batch_kb / spent : 0;
	// continua na tela uns segundos entre um arquivo e outro
	return batch_kb && (moving || seconds_now() - batch_last < 8);
}

static bool to_file(void *context, const uint8_t *from, size_t size)
{
	count_bytes(size);
	return fwrite(from, 1, size, context) == size;
}

static volatile bool ftp_enabled = true;

void ftp_set_enabled(bool enabled)
{
	ftp_enabled = enabled;
}

static void session(int fd)
{
	char line[LINE_MAX_], user[32] = "", cwd[PATH_MAX_] = "";
	char *const block = malloc(BLOCK);
	if (!block)
		return;
	bool logged = false;
	long long rest = 0; // posição pedida por REST para o próximo envio ou recebimento
	int passive = -1;
	static uint32_t passive_turn;
	size_t used = 0;
#ifdef NOSSA_SWITCH
	char rename_from[PATH_MAX_] = "";
#endif
	set_timeout(fd, 120);
	reply(fd, "220 Nossa Dash");
	for (;;) {
		char *end;
		while (!(end = memchr(line, '\n', used))) {
			if (used >= sizeof line - 1)
				used = 0;
			const int n = recv(fd, line + used, sizeof line - 1 - used, 0);
			if (n <= 0)
				goto out;
			used += (size_t)n;
		}
		if (!ftp_enabled) {
			reply(fd, "421 FTP desligado");
			break;
		}
		char command[LINE_MAX_];
		const size_t length = (size_t)(end - line) + 1;
		memcpy(command, line, length);
		command[length - 1] = 0;
		if (length >= 2 && command[length - 2] == '\r')
			command[length - 2] = 0;
		memmove(line, line + length, used - length);
		used -= length;
		char *arg = strchr(command, ' ');
		if (arg)
			*arg++ = 0;
		else
			arg = command + strlen(command);
		char path[PATH_MAX_], v[PATH_MAX_];

		// SITE fica de fora: SHOT e RUN esperam pela tela, que pode ser justo quem está esperando as tarefas
		const bool site = !strcasecmp(command, "SITE");
		const bool held __attribute__((cleanup(work_leave))) = !site && work_begin();
		if (!site && !held) {
			reply(fd, "421 a dash esta saindo");
			break;
		}
		if (!strcasecmp(command, "USER")) {
			snprintf(user, sizeof user, "%s", arg);
			logged = false;
			reply(fd, "331 senha");
		} else if (!strcasecmp(command, "PASS")) {
			logged = !strcmp(user, cfg_user) && !strcmp(arg, cfg_pass);
			if (!logged)
				sleep(2);
			reply(fd, logged ? "230 ok" : "530 login recusado");
		} else if (!strcasecmp(command, "QUIT")) {
			reply(fd, "221 tchau");
			break;
		} else if (!logged) {
			reply(fd, "530 faca login");
		} else if (!strcasecmp(command, "SYST")) {
			reply(fd, "215 UNIX Type: L8");
		} else if (!strcasecmp(command, "TYPE") || !strcasecmp(command, "NOOP")) {
			reply(fd, "200 ok");
		} else if (!strcasecmp(command, "PWD")) {
			reply(fd, "257 \"/%s\"", cwd);
		} else if (!strcasecmp(command, "CWD") || !strcasecmp(command, "CDUP")) {
			struct stat st = { 0 };
			if (!strcasecmp(command, "CDUP")) {
				char *slash = strrchr(cwd, '/');
				*(slash ? slash : cwd) = 0;
				reply(fd, "250 ok");
			} else if (join(cwd, arg, v) && (!v[0] || !strcasecmp(v, "Games") || is_drive_root(v) ||
					   (real_path(v, path) && stat(path, &st) == 0 && S_ISDIR(st.st_mode)))) {
				snprintf(cwd, sizeof cwd, "%s", v);
				reply(fd, "250 ok");
			} else {
				reply(fd, "550 pasta nao existe");
			}
		} else if (!strcasecmp(command, "MKD") || !strcasecmp(command, "RMD")) {
			const bool make = !strcasecmp(command, "MKD");
			const bool ok = join(cwd, arg, v) && may_folder(v) && real_path(v, path) &&
				(make ? mkdir(path, 0777) : rmdir(path)) == 0;
			if (ok && make)
				reply(fd, "257 \"/%s\"", v);
			else
				reply(fd, ok ? "250 ok" : "550 nao deu");
		} else if (!strcasecmp(command, "PASV")) {
			if (passive >= 0)
				close(passive);
			passive = -1;
			// uma porta recém-usada pode continuar presa: tenta as próximas
			int port = 0;
			for (int i = 0; i < 50 && passive < 0; i++) {
				// cada conexão tem a sua thread: ninguém pode ler o número que outra acabou de mudar
				port = 50001 + (int)(__atomic_fetch_add(&passive_turn, 1, __ATOMIC_SEQ_CST) % 200);
				passive = listen_on(port);
			}
#ifdef NOSSA_SWITCH
			if (passive >= 0)
				set_timeout(passive, 30); // o PC que pede e não vem não prende a conexão
#endif
			struct in_addr address = { 0 };
			xsdk_net_address(&address);
			const uint32_t ip = ntohl(address.s_addr);
			if (passive < 0)
				reply(fd, "425 sem porta");
			else
				reply(fd, "227 Entering Passive Mode (%u,%u,%u,%u,%d,%d)", (unsigned)(ip >> 24),
					(unsigned)((ip >> 16) & 255), (unsigned)((ip >> 8) & 255), (unsigned)(ip & 255),
					port >> 8, port & 255);
		} else if (!strcasecmp(command, "REST")) {
			rest = strtoll(arg, NULL, 10);
			reply(fd, "350 retomando");
		} else if (!strcasecmp(command, "SIZE")) {
			struct stat st;
			if (join(cwd, arg, v) && real_path(v, path) && stat(path, &st) == 0)
				reply(fd, "213 %lld", (long long)st.st_size);
			else
				reply(fd, "550 nao existe");
#ifdef NOSSA_SWITCH
		} else if (!strcasecmp(command, "FEAT")) {
			reply(fd, "211-Tem:\r\n UTF8\r\n SIZE\r\n REST STREAM\r\n211 fim");
		} else if (!strcasecmp(command, "OPTS")) {
			reply(fd, !strncasecmp(arg, "UTF8", 4) ? "200 ok" : "501 nao tem");
		} else if (!strcasecmp(command, "RNFR")) {
			struct stat st;
			const bool ok = join(cwd, arg, v) && real_path(v, path) && stat(path, &st) == 0;
			snprintf(rename_from, sizeof rename_from, "%s", ok ? path : "");
			reply(fd, ok ? "350 e o nome novo?" : "550 nao existe");
		} else if (!strcasecmp(command, "RNTO")) {
			struct stat st;
			bool ok = rename_from[0] && join(cwd, arg, v) && real_path(v, path);
			// troca um arquivo que já existe; uma pasta, nunca
			ok = ok && strcasecmp(rename_from, path) && (stat(path, &st) != 0 || S_ISREG(st.st_mode)) && rename(rename_from, path) == 0;
			rename_from[0] = 0;
			reply(fd, ok ? "250 ok" : "550 nao deu");
#endif
		} else if (!strcasecmp(command, "DELE")) {
			reply(fd, join(cwd, arg, v) && real_path(v, path) && remove(path) == 0 ? "250 apagado" : "550 nao apagou");
		} else if (!strcasecmp(command, "LIST") || !strcasecmp(command, "NLST") || !strcasecmp(command, "RETR") ||
			   !strcasecmp(command, "APPE") ||
			   !strcasecmp(command, "STOR")) {
			const bool append = !strcasecmp(command, "APPE");
			const bool store = append || !strcasecmp(command, "STOR"), retrieve = !strcasecmp(command, "RETR");
			const long long from_byte = rest;
			rest = 0;
			FILE *f = NULL;
			if (store || retrieve) {
				if (join(cwd, arg, v) && real_path(v, path))
				{
					// retomar envio é continuar do fim: só vale se REST bate com o que já está no HD
					struct stat st;
					const bool at_end = from_byte > 0 && stat(path, &st) == 0 && (long long)st.st_size == from_byte;
					if (!store) {
						f = fopen(path, "rb");
						if (f && from_byte && (from_byte > LONG_MAX || fseek(f, (long)from_byte, SEEK_SET) != 0)) {
							fclose(f);
							f = NULL;
						}
					} else if (append || at_end) {
						f = fopen(path, "ab");
					} else if (!from_byte) {
						f = fopen(path, "wb");
					}
				}
				if (!f) {
					reply(fd, "550 nao abriu");
					continue;
				}
			}
			if (passive < 0) {
				reply(fd, "425 use PASV");
			} else {
				reply(fd, "150 indo");
				const int data = accept(passive, NULL, NULL);
				bool ok = data >= 0;
#ifdef NOSSA_SWITCH
				if (ok)
					set_timeout(data, 30); // aqui vale para enviar também
#endif
				if (ok && store) {
					if (seconds_now() - batch_last > 15)
						batch_reset();
					moving = true;
				}
				if (ok && store) {
					set_timeout(data, 30);
					setvbuf(f, NULL, _IONBF, 0);
					int from = data;
					ok = pipe_copy(from_socket, &from, to_file, f, &work_stop);
				} else if (ok && retrieve) {
					size_t n;
					while (ok && !work_closing() && (n = fread(block, 1, BLOCK, f)) > 0)
						for (size_t sent = 0; ok && sent < n;) {
							const int s = send(data, block + sent, n - sent, 0);
							ok = s > 0;
							sent += ok ? (size_t)s : 0;
						}
				} else if (ok) {
					// clientes mandam opções como "-a": ignora
					const char *where = arg[0] == '-' ? "" : arg;
					if (join(cwd, where, v))
						send_list(data, v, !strcasecmp(command, "NLST"));
				}
				if (moving) {
					batch_files += ok ? 1 : 0;
					batch_last = seconds_now();
					moving = false;
				}
				if (data >= 0)
					close(data);
				close(passive);
				passive = -1;
				if (f && fclose(f) != 0)
					ok = false;
				f = NULL;
				reply(fd, ok ? "226 pronto" : "451 falhou");
			}
			if (f)
				fclose(f);
		} else if (!strcasecmp(command, "SITE")) {
			if (!strncasecmp(arg, "TOTAL ", 6)) {
				// o PC avisa quanto vai mandar ao todo, para a barra ter porcentagem
				batch_reset();
				batch_total_kb = (uint32_t)(strtoll(arg + 6, NULL, 10) / 1024);
				reply(fd, "200 ok");
			} else if (!strcasecmp(arg, "SHOT")) {
				shot_state = 1;
				for (int i = 0; i < 600 && shot_state == 1; i++)
					nanosleep(&(struct timespec){ .tv_nsec = 50000000 }, NULL);
				reply(fd, shot_state == 2 ? "200 tela.raw" : "451 sem captura");
				shot_state = 0;
			} else if (!strncasecmp(arg, "KEY ", 4)) {
				key_mask = (uint16_t)strtoul(arg + 4, NULL, 16);
				nanosleep(&(struct timespec){ .tv_nsec = 150000000 }, NULL);
				reply(fd, "200 apertado");
			#ifdef NOSSA_DEBUG
			// Depuração (memória, copiar qualquer arquivo, carregar plugin): só com -DNOSSA_DEBUG.
			} else if (!strncasecmp(arg, "COPY ", 5)) {
				// SITE COPY origem: copia qualquer arquivo do console para game:\copia.bin, para o PC baixar
				FILE *in = fopen(arg + 5, "rb");
				FILE *out = in ? fopen("game:\\copia.bin", "wb") : NULL;
				bool ok = out != NULL;
				char buf[16384];
				size_t n;
				while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
					ok = fwrite(buf, 1, n, out) == n;
				if (in)
					fclose(in);
				if (out && fclose(out) != 0)
					ok = false;
				reply(fd, ok ? "200 copia.bin" : "451 nao copiou");
			} else if (!strncasecmp(arg, "SECTION ", 8)) {
				// SITE SECTION modulo.xex nome: recurso de um módulo carregado, já descompactado, em game:\\copia.bin
				char module[64], name[16];
				HANDLE h = 0;
				const void *data = NULL;
				uint32_t size = 0;
				bool ok = sscanf(arg + 8, "%63s %15s", module, name) == 2 && XexGetModuleHandle(module, &h) == 0 && h &&
					NT_SUCCESS(XexGetModuleSection(h, name, &data, &size)) && data;
				FILE *out = ok ? fopen("game:\\copia.bin", "wb") : NULL;
				ok = out && fwrite(data, 1, size, out) == size;
				if (out)
					fclose(out);
				reply(fd, ok ? "200 copia.bin" : "451 sem modulo ou recurso");
			} else if (!strncasecmp(arg, "STUBS ", 6)) {
				// SITE STUBS modulo.xex: quantos stubs levam ao XexGetModuleSection do kernel e quantos ao plugin
				HANDLE k = 0, h = 0;
				void *target = NULL;
				char line[160] = "451 sem modulo";
				if (XexGetModuleHandle("xboxkrnl.exe", &k) == 0 && NT_SUCCESS(XexGetProcedureAddress(k, 0x196, &target)) &&
					XexGetModuleHandle(arg + 6, &h) == 0 && h) {
					const LDR_DATA_TABLE_ENTRY *e = (const LDR_DATA_TABLE_ENTRY *)h;
					const uint32_t t = (uint32_t)(uintptr_t)target;
					const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)e->image_base;
					int to_kernel = 0, to_plugin = 0, any_section = 0;
					for (uint32_t i = 0; i + 4 <= e->image_size / 4; i++) {
						if ((p[i] & 0xFFFF0000) != 0x3D600000 || (p[i + 1] & 0xFFFF0000) != 0x616B0000 || p[i + 2] != 0x7D6903A6 ||
							p[i + 3] != 0x4E800420)
							continue;
						const uint32_t to = (p[i] & 0xFFFF) << 16 | (p[i + 1] & 0xFFFF);
						to_kernel += to == t;
						to_plugin += (to >> 20) == 0x914;
						any_section++;
					}
					snprintf(line, sizeof line, "200 base %08X tam %u alvo %08X stubs %d kernel %d plugin %d",
						(unsigned)e->image_base, (unsigned)e->image_size, (unsigned)t, any_section, to_kernel, to_plugin);
				}
				reply(fd, line);
			} else if (!strncasecmp(arg, "PEEK ", 5)) {
				// SITE PEEK endereço tamanho: memória do console em game:\\copia.bin (só páginas válidas)
				char *end;
				const uint32_t at = (uint32_t)strtoul(arg + 5, &end, 16);
				const uint32_t n = (uint32_t)strtoul(end, NULL, 16);
				FILE *out = fopen("game:\\copia.bin", "wb");
				uint32_t done = 0;
				while (out && done < n && MmIsAddressValid((const void *)(uintptr_t)(at + done))) {
					const uint32_t page_left = 0x1000 - ((at + done) & 0xFFF);
					const uint32_t chunk = n - done < page_left ? n - done : page_left;
					fwrite((const void *)(uintptr_t)(at + done), 1, chunk, out);
					done += chunk;
				}
				if (out)
					fclose(out);
				char line[64];
				snprintf(line, sizeof line, "200 %u bytes", (unsigned)done);
				reply(fd, line);
			} else if (!strncasecmp(arg, "CP ", 3) && strchr(arg + 3, '|')) {
				// SITE CP origem|destino: copia entre quaisquer caminhos do console
				char src[256];
				snprintf(src, sizeof src, "%.*s", (int)(strchr(arg + 3, '|') - (arg + 3)), arg + 3);
				FILE *in = fopen(src, "rb");
				FILE *out = in ? fopen(strchr(arg + 3, '|') + 1, "wb") : NULL;
				bool ok = out != NULL;
				char buf[16384];
				size_t n;
				while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
					ok = fwrite(buf, 1, n, out) == n;
				if (in)
					fclose(in);
				if (out && fclose(out) != 0)
					ok = false;
				reply(fd, ok ? "200 copiado" : "451 nao copiou");
			} else if (!strncasecmp(arg, "RM ", 3)) {
				reply(fd, remove(arg + 3) == 0 ? "200 apagado" : "451 nao apagou");
			} else if (!strncasecmp(arg, "MOD ", 4)) {
				// SITE MOD modulo.xex: de onde o módulo carregado veio (nome completo, UTF-16)
				HANDLE h = 0;
				char line[200] = "451 sem modulo";
				if (XexGetModuleHandle(arg + 4, &h) == 0 && h) {
					const LDR_DATA_TABLE_ENTRY *e = (const LDR_DATA_TABLE_ENTRY *)h;
					const uint16_t chars = (uint16_t)(e->full_dll_name[0] >> 16) / 2;
					const uint16_t *name = (const uint16_t *)(uintptr_t)e->full_dll_name[1];
					int n = snprintf(line, sizeof line, "200 base %08X ", (unsigned)e->image_base);
					for (int i = 0; name && i < chars && n < (int)sizeof line - 1; i++)
						line[n++] = name[i] < 128 ? (char)name[i] : '?';
					line[n] = 0;
				}
				reply(fd, line);
			} else if (!strcasecmp(arg, "MODS")) {
				// SITE MODS: todos os módulos carregados, em game:\\lista.txt (base, tamanho, nome completo)
				HANDLE h = 0;
				FILE *out = XexGetModuleHandle("xboxkrnl.exe", &h) == 0 ? fopen("game:\\lista.txt", "wb") : NULL;
				const LDR_DATA_TABLE_ENTRY *first = (const LDR_DATA_TABLE_ENTRY *)h, *e = first;
				for (int guard = 0; out && e && guard < 200; guard++) {
					const uint16_t chars = (uint16_t)(e->full_dll_name[0] >> 16) / 2;
					const uint16_t *name = (const uint16_t *)(uintptr_t)e->full_dll_name[1];
					fprintf(out, "%08X %08X ", (unsigned)e->image_base, (unsigned)e->image_size);
					for (int i = 0; name && MmIsAddressValid(name) && i < chars; i++)
						fputc(name[i] < 128 ? (char)name[i] : '?', out);
					fputc('\n', out);
					e = (const LDR_DATA_TABLE_ENTRY *)(uintptr_t)e->links[0];
					if (e == first || !MmIsAddressValid(e))
						break;
				}
				if (out)
					fclose(out);
				reply(fd, out ? "200 lista.txt" : "451 falhou");
			} else if (!strncasecmp(arg, "LOAD ", 5)) {
				// SITE LOAD caminho\\plugin.xex: carrega um plugin agora
				char line[64];
				snprintf(line, sizeof line, "200 0x%08X", (unsigned)system_load_plugin(arg + 5));
				reply(fd, line);
			} else if (!strncasecmp(arg, "POKE ", 5)) {
				// SITE POKE endereço valor: grava uma palavra de 32 bits (só em página válida)
				char *end;
				const uint32_t at = (uint32_t)strtoul(arg + 5, &end, 16);
				const uint32_t value = (uint32_t)strtoul(end, NULL, 16);
				bool ok = (at & 3) == 0 && MmIsAddressValid((const void *)(uintptr_t)at);
				if (ok)
					*(volatile uint32_t *)(uintptr_t)at = value;
				reply(fd, ok ? "200 gravado" : "451 endereco invalido");
			} else if (!strncasecmp(arg, "MKD ", 4)) {
				reply(fd, mkdir(arg + 4, 0777) == 0 ? "200 criada" : "451 nao criou");
			} else if (!strncasecmp(arg, "LIST ", 5)) {
				// SITE LIST pasta: nomes de qualquer pasta do console em game:\lista.txt
				DIR *d = opendir(arg + 5);
				FILE *out = d ? fopen("game:\\lista.txt", "wb") : NULL;
				struct dirent *e;
				while (out && (e = readdir(d)) != NULL)
					fprintf(out, "%s\n", e->d_name);
				if (d)
					closedir(d);
				if (out)
					fclose(out);
				reply(fd, out ? "200 lista.txt" : "451 nao abriu");
			#endif
			} else if (!strncasecmp(arg, "RUN ", 4) && safe_path(arg + 4, path)) {
				snprintf(run_name, sizeof run_name, "%.60s", arg + 4);
				reply(fd, "200 abrindo");
				run_flag = true;
			} else {
				reply(fd, "502 comando SITE desconhecido");
			}
		} else {
			reply(fd, "502 nao sei");
		}
	}
out:
	if (passive >= 0)
		close(passive);
	free(block);
}

static int clients; // conexões abertas

static void *client_thread(void *argument)
{
	const int client = (int)(intptr_t)argument;
	session(client);
	close(client);
	__atomic_sub_fetch(&clients, 1, __ATOMIC_SEQ_CST);
	return NULL;
}

static void *serve(void *unused)
{
	(void)unused;
	int server = -1;
	// a rede pode demorar a subir
	for (int i = 0; i < 60 && server < 0; i++) {
		server = listen_on(PORT);
		if (server < 0)
			sleep(1);
	}
	if (server < 0) {
		xsdk_log_write("ftp: nao abriu a porta %d", PORT);
		return NULL;
	}
	xsdk_log_write("ftp: ouvindo na porta %d", PORT);
	for (;;) {
#ifdef NOSSA_SWITCH
		// depois de dormir ou trocar de rede, a porta aberta pode não ouvir mais nada: abre de novo de tempos em tempos
		if (server < 0)
			server = listen_on(PORT);
		if (server >= 0)
			set_timeout(server, 15);
		const int client = server < 0 ? -1 : accept(server, NULL, NULL);
		if (client < 0 && server >= 0) {
			close(server);
			server = -1;
			if (!work_closing())
				continue;
		}
#else
		const int client = accept(server, NULL, NULL);
#endif
		if (client < 0) {
			sleep(1);
			continue;
		}
		if (!ftp_enabled) {
			reply(client, "421 FTP desligado na dash");
			close(client);
			continue;
		}
#ifdef NOSSA_SWITCH
		if (__atomic_load_n(&clients, __ATOMIC_SEQ_CST) >= MAX_CLIENTS) {
			reply(client, "421 conexoes demais");
			close(client);
			continue;
		}
#endif
		// um por conexão: quem envia jogo não trava os outros
		pthread_t thread;
		__atomic_add_fetch(&clients, 1, __ATOMIC_SEQ_CST);
		if (pthread_create(&thread, NULL, client_thread, (void *)(intptr_t)client) != 0) {
			close(client);
			__atomic_sub_fetch(&clients, 1, __ATOMIC_SEQ_CST);
		} else
			pthread_detach(thread);
	}
}

#ifdef NOSSA_SWITCH
const char *ftp_login(void)
{
	static char both[sizeof cfg_user + sizeof cfg_pass + 4];
	snprintf(both, sizeof both, "%s / %s", cfg_user, cfg_pass);
	return both;
}

// Cada console com a sua senha, sem letras que se confundem na tela.
static void make_login(void)
{
	static const char letters[] = "abcdefghjkmnpqrstuvwxyz23456789"; // 31
	struct stat st;
	if (stat("game:\\ftp.cfg", &st) == 0)
		return;
	char pass[9] = "";
	for (int i = 0; i < 8;) {
		uint8_t r;
		porte_sorteia(&r, 1);
		if (r < 248) // 8 x 31: todas com a mesma chance
			pass[i++] = letters[r % 31];
	}
	FILE *f = fopen("game:\\ftp.cfg", "wb");
	if (f) {
		fprintf(f, "nossa %s\r\n", pass);
		fclose(f);
	}
}
#endif

bool ftp_start(void)
{
#ifdef NOSSA_SWITCH
	make_login();
#endif
	FILE *f = fopen("game:\\ftp.cfg", "rb");
	if (!f)
		return false;
	const bool read = fscanf(f, "%31s %31s", cfg_user, cfg_pass) == 2 && cfg_user[0] && cfg_pass[0];
	fclose(f);
	pthread_t thread;
	return read && pthread_create(&thread, NULL, serve, NULL) == 0;
}
