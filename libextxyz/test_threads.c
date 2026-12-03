// Several threads read the frames of one file at the same time, each from a
// FILE * and with a grammar of its own, and each has to get what one thread
// alone gets. The frames are small and many, with their Properties strings
// different from one to the next, as it is the comment line whose parsing
// used to go wrong (strtok()).
//
// usage: test_threads scratch-file [threads [passes]]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "extxyz_kv_grammar.h"
#include "extxyz.h"

#define N_FRAMES 200

static const char *fname;
static int n_passes = 20;

typedef struct {
    int ok;             // every read succeeded
    long frames, atoms; // read in all
    double sum;         // of every real and integer value read
    char error_message[1024];
} Result;

static void *read_all(void *arg) {
    Result *r = (Result *) arg;
    cleri_grammar_t *kv_grammar = compile_extxyz_kv_grammar();
    r->ok = 1; r->frames = r->atoms = 0; r->sum = 0; r->error_message[0] = 0;
    for (int pass = 0; pass < n_passes && r->ok; pass++) {
        FILE *fp = fopen(fname, "rb");
        if (! fp) { r->ok = 0; break; }
        for (int f = 0; f < N_FRAMES; f++) {
            int nat;
            DictEntry *info, *arrays;
            if (! extxyz_read_ll_opts(kv_grammar, fp, &nat, &info, &arrays, NULL, r->error_message, 1, 1)) {
                r->ok = 0;
                break;
            }
            r->frames++;
            r->atoms += nat;
            for (DictEntry *e = arrays; e; e = e->next) {
                int n = nat * (e->nrows == 0 ? 1 : e->ncols);
                if (e->data_t == data_f) for (int i = 0; i < n; i++) r->sum += ((double *) e->data)[i];
                if (e->data_t == data_i) for (int i = 0; i < n; i++) r->sum += ((int *) e->data)[i];
            }
            free_dict(info);
            free_dict(arrays);
        }
        fclose(fp);
    }
    cleri_grammar_free(kv_grammar);
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s scratch-file [threads [passes]]\n", argv[0]);
        return 2;
    }
    fname = argv[1];
    int n_threads = (argc > 2) ? atoi(argv[2]) : 4;
    if (argc > 3) n_passes = atoi(argv[3]);
    if (n_threads < 1 || n_threads > 64) n_threads = 4;

    FILE *fp = fopen(fname, "wb");
    if (! fp) { fprintf(stderr, "ERROR: could not write '%s'\n", fname); return 2; }
    for (int f = 0; f < N_FRAMES; f++) {
        int nat = 2 + f % 5, extra = f % 4;
        fprintf(fp, "%d\nLattice=\"%d 0 0 0 %d 0 0 0 %d\" Properties=species:S:1:pos:R:3", nat, 5+f, 6+f, 7+f);
        for (int k = 0; k < extra; k++) fprintf(fp, ":%s%d_%d:%s:%d", (k % 2) ? "tag" : "w", f, k, (k % 2) ? "I" : "R", 1 + k % 3);
        fprintf(fp, " frame=%d energy=%.3f\n", f, -1.5*f);
        for (int i = 0; i < nat; i++) {
            fprintf(fp, "Si %.4f %.4f %.4f", 0.1*i + f, 0.2*i, 0.3*i - f);
            for (int k = 0; k < extra; k++)
                for (int c = 0; c < 1 + k % 3; c++) {
                    if (k % 2) fprintf(fp, " %d", f + i + c);
                    else fprintf(fp, " %.3f", 0.5*f - i + c);
                }
            fprintf(fp, "\n");
        }
    }
    fclose(fp);

    // what one thread alone reads
    Result alone;
    read_all(&alone);
    if (! alone.ok || alone.frames != (long) N_FRAMES * n_passes) {
        fprintf(stderr, "FAIL: one thread alone read %ld of %ld frames: %s\n",
                alone.frames, (long) N_FRAMES * n_passes, alone.error_message);
        return 1;
    }

    pthread_t *thread = (pthread_t *) malloc(n_threads * sizeof(pthread_t));
    Result *result = (Result *) malloc(n_threads * sizeof(Result));
    for (int t = 0; t < n_threads; t++)
        if (pthread_create(&thread[t], NULL, read_all, &result[t])) {
            fprintf(stderr, "ERROR: could not start thread %d\n", t);
            return 2;
        }
    for (int t = 0; t < n_threads; t++) pthread_join(thread[t], NULL);

    int failed = 0;
    for (int t = 0; t < n_threads; t++)
        if (! result[t].ok || result[t].frames != alone.frames ||
            result[t].atoms != alone.atoms || result[t].sum != alone.sum) {
            fprintf(stderr, "FAIL: thread %d of %d read %ld frames, %ld atoms, sum %.6f; "
                    "one alone reads %ld, %ld, %.6f%s%s\n", t, n_threads,
                    result[t].frames, result[t].atoms, result[t].sum,
                    alone.frames, alone.atoms, alone.sum,
                    result[t].ok ? "" : ": ", result[t].ok ? "" : result[t].error_message);
            failed = 1;
        }
    free(thread);
    free(result);
    remove(fname);
    if (! failed) printf("%d threads each read %ld frames, %ld atoms, as one alone does\n",
                         n_threads, alone.frames, alone.atoms);
    return failed;
}
