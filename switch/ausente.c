// Partes da dash que ainda não foram trazidas para o Switch: FTP, cópia de disco, atualização, Loja, chat e downloads.
// Respondem como se não houvesse conexão. A atualização fica fora de propósito: a do GitHub é a dash.xex do Xbox.
#include "../nossa-dash/chat.h"
#include "../nossa-dash/community.h"
#include "../nossa-dash/ftp.h"
#include "../nossa-dash/package.h"
#include "../nossa-dash/ports.h"
#include "../nossa-dash/transfer.h"
#include "../nossa-dash/update.h"

#include <stdio.h>
#include <string.h>

#define NOT_YET "Ainda não disponível no Switch"

bool ftp_progress(FtpProgress *p) { *p = (FtpProgress){ 0 }; return false; }
bool ftp_start(void) { return false; }
void ftp_set_enabled(bool enabled) { (void)enabled; }
bool ftp_shot_wanted(void) { return false; }
void ftp_shot_done(bool ok) { (void)ok; }
const char *ftp_run_wanted(void) { return NULL; }
uint16_t ftp_key_wanted(void) { return 0; }

void transfer_disc(void) {}
void transfer_cancel(void) {}
bool transfer_busy(void) { return false; }
const char *transfer_status(void) { return "O Switch não tem leitor de disco"; }
float transfer_progress(void) { return -1; }
bool transfer_speed(float *mb, int *minutes) { (void)mb; (void)minutes; return false; }
bool transfer_changed(void) { return false; }

void update_check(const char *running) { (void)running; }
void update_install(void) {}
int update_state(void) { return UPDATE_IDLE; }
const char *update_version(void) { return ""; }
const char *update_error(void) { return NOT_YET; }
float update_progress(void) { return 0; }
void update_watch(const char *running) { (void)running; }
void update_cancel(void) {}
bool update_cancelling(void) { return false; }
void update_repair(void) {}
const char *update_program(void) { return ""; }
int update_get(const char *address, uint8_t *to, size_t room) { (void)address; (void)to; (void)room; return -1; }
int update_stream(const char *address, uint32_t size, UpdateSink put, void *context, const volatile bool *stop)
{
	(void)address, (void)size, (void)put, (void)context, (void)stop;
	return -1;
}
const char *update_why(int result) { (void)result; return NOT_YET; }

bool package_install(const Package *p) { (void)p; return false; }
void package_cancel(void) {}
int package_state(void) { return PACKAGE_IDLE; }
bool package_busy(void) { return false; }
float package_progress(void) { return 0; }
const char *package_error(void) { return NOT_YET; }
bool package_try_again(void) { return false; }
void package_seen(void) {}
int package_look(const char *folder, char *version, size_t size) { (void)folder; if (size) version[0] = 0; return PACKAGE_NONE; }
bool package_remove(const char *folder) { (void)folder; return false; }
bool package_left_over(void) { return false; }
bool package_title(const char *folder, char *out, size_t size) { (void)folder; (void)out; (void)size; return false; }
bool package_owns(const char *folder, const char *name) { (void)folder; (void)name; return false; }

bool ports_frame(bool seen) { (void)seen; return false; }
void ports_start(void) {}
void ports_look(void) {}
bool ports_looked(void) { return true; }
int ports_count(void) { return 0; }
const Port *port_at(int i) { static const Port none; (void)i; return &none; }
int port_state(int i) { (void)i; return PORT_NEW; }
bool port_old(int i) { (void)i; return false; }
bool port_by_hand(int i) { (void)i; return false; }
bool port_has_art(int i, bool banner) { (void)i; (void)banner; return false; }
void port_art(int i, char *out, size_t size) { (void)i; if (size) out[0] = 0; }
void port_program(int i, char *out, size_t size) { (void)i; if (size) out[0] = 0; }
bool port_install(int i) { (void)i; return false; }
bool port_remove(int i) { (void)i; return false; }
int port_place(int i) { (void)i; return 0; }
bool port_leaving(int i) { (void)i; return false; }
void port_unqueue(int i) { (void)i; }
int ports_waiting(void) { return 0; }
bool ports_retry(void) { return false; }
int port_working(void) { return -1; }
bool ports_space(float *free_gb, float *total_gb) { (void)free_gb; (void)total_gb; return false; }

void chat_start(const char *host, int port, const char *nick, const char *lobby) { (void)host; (void)port; (void)nick; (void)lobby; }
void chat_stop(void) {}
int chat_state(void) { return CHAT_OFF; }
const char *chat_error(void) { return NOT_YET; }
const char *chat_nick(void) { return ""; }
const char *chat_lobby(void) { return ""; }
uint32_t chat_version(void) { return 0; }
void chat_join(const char *room, const char *key) { (void)room; (void)key; }
void chat_part(const char *room) { (void)room; }
void chat_say(const char *target, const char *text) { (void)target; (void)text; }
void chat_topic(const char *room, const char *topic) { (void)room; (void)topic; }
void chat_list_rooms(void) {}
void chat_party(const char *room, const char *key) { (void)room; (void)key; }
void chat_invite(const char *nick, const char *room, const char *key) { (void)nick; (void)room; (void)key; }
int chat_lines(const char *room, ChatLine *out, int max) { (void)room; (void)out; (void)max; return 0; }
int chat_rooms(ChatRoom *out, int max) { (void)out; (void)max; return 0; }
int chat_people(const char *room, char (*out)[CHAT_NICK], int max) { (void)room; (void)out; (void)max; return 0; }
int chat_joined(char (*out)[CHAT_NAME], int max) { (void)out; (void)max; return 0; }
bool chat_take_invite(ChatInvite *out) { (void)out; return false; }
int chat_talks(ChatTalk *out, int max) { (void)out; (void)max; return 0; }
void chat_seen(const char *nick) { (void)nick; }
bool chat_take_message(char out[CHAT_NICK]) { (void)out; return false; }
int chat_friends(ChatFriend *out, int max) { (void)out; (void)max; return 0; }
bool chat_is_friend(const char *nick) { (void)nick; return false; }
void chat_friend(const char *nick, bool add) { (void)nick; (void)add; }
bool chat_is_blocked(const char *nick) { (void)nick; return false; }
void chat_block(const char *nick, bool block) { (void)nick; (void)block; }
