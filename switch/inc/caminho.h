// Incluído antes de tudo: faz as funções de arquivo aceitarem os caminhos da dash, como "game:\\dados.txt".
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#ifdef __SWITCH__
#include <pthread.h>
#include <time.h>
#endif
#include <unistd.h>

const char *porte_caminho(const char *path);
int porte_stat(const char *path, struct stat *st);
int porte_rename(const char *from, const char *to);
#ifndef PORTE_CAMINHO_H
#define PORTE_CAMINHO_H
#define fopen(p, m) fopen(porte_caminho(p), m)
#define open(p, ...) open(porte_caminho(p), __VA_ARGS__)
#define mkdir(p, m) mkdir(porte_caminho(p), m)
#define rmdir(p) rmdir(porte_caminho(p))
#define remove(p) remove(porte_caminho(p))
#define opendir(p) opendir(porte_caminho(p))
#define statvfs(p, s) statvfs(porte_caminho(p), s)
#define rename(a, b) porte_rename(a, b)
#define stat(p, s) porte_stat(p, s)
#ifdef __SWITCH__
// as threads da dash não terminam sozinhas, e no Switch precisam terminar antes de sair (sistema_switch.c)
int porte_pthread_create(pthread_t *out, const pthread_attr_t *attr, void *(*work)(void *), void *with);
int porte_pthread_join(pthread_t thread, void **out);
int porte_pthread_detach(pthread_t thread);
int porte_nanosleep(const struct timespec *wait, struct timespec *rest);
#define pthread_create(t, a, w, p) porte_pthread_create(t, a, w, p)
#define pthread_join(t, o) porte_pthread_join(t, o)
#define pthread_detach(t) porte_pthread_detach(t)
#define nanosleep(w, r) porte_nanosleep(w, r)
#define sleep(s) porte_nanosleep(&(struct timespec){ .tv_sec = (s) }, NULL)
#endif
#endif
