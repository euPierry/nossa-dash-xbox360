// Faz as funções de arquivo aceitarem caminhos do Xbox no PC: "hdd:\\Games\\X" vira "<pasta do teste>/hdd/Games/X".
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

const char *casa(const char *path);
#define fopen(p, m) fopen(casa(p), m)
#define open(p, ...) open(casa(p), __VA_ARGS__)
#define mkdir(p, m) mkdir(casa(p), m)
#define rmdir(p) rmdir(casa(p))
#define remove(p) remove(casa(p))
#define opendir(p) opendir(casa(p))
#define rename(a, b) casa_rename(a, b)
int casa_rename(const char *a, const char *b);
int casa_stat(const char *path, struct stat *st);
#define stat(p, s) casa_stat(p, s)
