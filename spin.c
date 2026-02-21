// usleep() requer _XOPEN_SOURCE >= 500 no glibc
#define _XOPEN_SOURCE 600

#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct
{
    int id;
    int do_yield;
    volatile uint64_t counter;
    // padding para evitar false-sharing entre threads
    char _pad[64 - sizeof(int) * 2 - sizeof(uint64_t)];
} worker_t;

static worker_t *workers;
static int nthreads = 2;
static int seconds_run = 10;

static void *thread_fn(void *arg)
{
    worker_t *w = (worker_t *)arg;
    for (;;)
    {
        w->counter++;
        if (w->do_yield && (w->counter % 1000000ULL == 0))
            sched_yield();
    }
    return NULL;
}

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "Uso: %s [--threads N] [--seconds T] [--yield]\n"
            "  --threads N   número de threads (padrão: 2)\n"
            "  --seconds T   duração da medição em segundos (padrão: 10)\n"
            "  --yield       ativa sched_yield() a cada 1M iterações\n",
            prog);
    exit(EXIT_FAILURE);
}

int main(int argc, char **argv)
{
    int do_yield = 0;

    for (int i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--threads") && i + 1 < argc)
            nthreads = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc)
            seconds_run = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--yield"))
            do_yield = 1;
        else
            usage(argv[0]);
    }

    if (nthreads < 1 || seconds_run < 1)
    {
        fprintf(stderr, "Erro: threads >= 1 e sec >= 1.\n");
        return EXIT_FAILURE;
    }

    workers = calloc((size_t)nthreads, sizeof(worker_t));
    pthread_t *ths = calloc((size_t)nthreads, sizeof(pthread_t));

    for (int i = 0; i < nthreads; i++)
    {
        workers[i].id = i;
        workers[i].do_yield = do_yield;
        pthread_create(&ths[i], NULL, thread_fn, &workers[i]);
    }

    uint64_t *last = calloc((size_t)nthreads, sizeof(uint64_t));
    int64_t t0 = now_ms();

    for (int s = 0; s < seconds_run; s++)
    {
        usleep(1000000);

        uint64_t sum = 0;
        for (int i = 0; i < nthreads; i++)
        {
            uint64_t cur = workers[i].counter;
            uint64_t delta = cur - last[i];
            last[i] = cur;
            sum += delta;
        }

        printf("t=%.1fs  sum=%llu/s\n",
               (now_ms() - t0) / 1000.0,
               (unsigned long long)sum);
        fflush(stdout);
    }

    free(workers);
    free(ths);
    free(last);
    return EXIT_SUCCESS;
}
