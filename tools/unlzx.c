// unlzx in.bin out.bin window_size out_size
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "system.h"
#include "lzx.h"
struct mem { unsigned char *p; size_t n, at; };
struct mspack_file_p { struct mem m; };
static struct mem *IN, *OUT;
static int r(struct mspack_file *f, void *b, int n){ struct mem *m=(struct mem*)f; if (n > (int)(m->n-m->at)) n=(int)(m->n-m->at); memcpy(b,m->p+m->at,n); m->at+=n; return n; }
static int w(struct mspack_file *f, void *b, int n){ struct mem *m=(struct mem*)f; if (m->at+n>m->n) n=(int)(m->n-m->at); memcpy(m->p+m->at,b,n); m->at+=n; return n; }
static void *al(struct mspack_system *s, size_t n){ return malloc(n); }
static void fr(void *p){ free(p); }
static void cp(void *a, void *b, size_t n){ memmove(b,a,n); }
int main(int c, char **v){
  FILE *f=fopen(v[1],"rb"); fseek(f,0,2); size_t n=ftell(f); rewind(f);
  struct mem in={malloc(n),n,0}; fread(in.p,1,n,f); fclose(f);
  size_t win=strtoul(v[3],0,0), outn=strtoul(v[4],0,0);
  struct mem out={calloc(1,outn),outn,0};
  int bits=0; while ((1u<<bits)<win) bits++;
  struct mspack_system sys={0}; sys.read=r; sys.write=w; sys.alloc=al; sys.free=fr; sys.copy=cp;
  struct lzxd_stream *s=lzxd_init(&sys,(struct mspack_file*)&in,(struct mspack_file*)&out,bits,0,0x8000,(off_t)outn,0);
  int e=s?lzxd_decompress(s,(off_t)outn):-1;
  fprintf(stderr,"bits %d err %d wrote %zu\n",bits,e,out.at);
  f=fopen(v[2],"wb"); fwrite(out.p,1,out.at,f); fclose(f); return e;
}
