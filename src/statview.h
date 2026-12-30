/* m68: the Character stats window: what jstats.h names, for each character with a file of stats in Media/Player. */
#pragma once
#include <stddef.h>
#include <stdint.h>

struct nk_context;
typedef struct {
    void (*path)(char *out, const char *rel);               /* "Media/Player/Beat.bin": where it is (LPATH) */
    void (*backup)(char *out, const char *rel);             /* where its original is kept, once it's changed */
    int (*write)(const char *rel, const uint8_t *b, size_t n);      /* its original kept first; 0 done */
    int (*put_back)(const char *rel);                       /* its original; 1 done */
    const char *(*name)(const char *file);                  /* "Bis.bin": Rhyth; NULL not known */
} SVGame;

int  sv_open(const SVGame *g, const char *file);            /* at that character ("Beat.dat" does), or NULL. How many there are */
void sv_close(void);
int  sv_is_open(void);
int  sv_unsaved(void);
void sv_draw(struct nk_context *ctx, float x, float y, float w, float h, float row, char *msg, size_t msgn);
void sv_test(const char *edits, char *msg, size_t msgn);    /* (tests) "who Beat;set 0 200;undo;reset;save;list" */
