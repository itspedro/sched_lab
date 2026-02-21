#define _POSIX_C_SOURCE 200809L
#ifdef __linux__
#define _GNU_SOURCE
#endif

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_RUNS 32
#define MAX_SAMPLES 256 // amostras por rodada (segundos)
#define SPIN_BIN "./bin/spin"

typedef struct
{
    char label[128];
    char label_slug[128];
    int runs;
    int seconds;
    int nice_val; // INT_MIN = não alterar
    int use_json;
    char spin_extra[256];
    char logdir[256];
} config_t;

static void die(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "Uso: %s --label <nome> [opções]\n"
            "  --label  <str>   nome do cenário (obrigatório)\n"
            "  --runs   <N>     número de rodadas  (padrão: 3)\n"
            "  --seconds <T>    segundos por rodada (padrão: 10)\n"
            "  --nice   <N>     aplica nice(N) antes de executar spin\n"
            "  --json           saída em JSON\n"
            "  --logdir <dir>   salva séries em spin_<label>_runN.log\n"
            "  --spin-args <s>  argumentos extras para spin (ex: \"--yield\")\n",
            prog);
    exit(EXIT_FAILURE);
}

static int parse_spin_line(const char *line, uint64_t *out)
{
    const char *p = strstr(line, "sum=");
    if (!p)
        return 0;
    p += 4;
    char *end;
    uint64_t v = (uint64_t)strtoull(p, &end, 10);
    if (end == p)
        return 0;
    *out = v;
    return 1;
}

static void slugify_label(const char *src, char *dst, size_t dst_sz)
{
    size_t j = 0;
    int prev_underscore = 1;

    for (size_t i = 0; src[i] != '\0' && j + 1 < dst_sz; i++)
    {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c))
        {
            dst[j++] = (char)tolower(c);
            prev_underscore = 0;
        }
        else if (!prev_underscore)
        {
            dst[j++] = '_';
            prev_underscore = 1;
        }
    }

    while (j > 0 && dst[j - 1] == '_')
        j--;

    if (j == 0 && dst_sz > 1)
    {
        strncpy(dst, "unnamed", dst_sz - 1);
        dst[dst_sz - 1] = '\0';
        return;
    }

    dst[j] = '\0';
}

static double run_spin_once(const config_t *cfg, int run_idx)
{
    char sec_str[16], thr_str[4];
    snprintf(sec_str, sizeof(sec_str), "%d", cfg->seconds);
    snprintf(thr_str, sizeof(thr_str), "2");

    int pipefd[2];
    if (pipe(pipefd) < 0)
        die("pipe() falhou");

    pid_t pid = fork();
    if (pid < 0)
        die("fork() falhou");

    if (pid == 0)
    {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);

        if (cfg->nice_val != __INT_MAX__)
        {
            if (setpriority(PRIO_PROCESS, 0, cfg->nice_val) != 0)
                perror("setpriority (aviso)");
        }

        char *args[16];
        int na = 0;
        args[na++] = SPIN_BIN;
        args[na++] = "--seconds";
        args[na++] = sec_str;
        args[na++] = "--threads";
        args[na++] = thr_str;

        char extra_copy[256];
        strncpy(extra_copy, cfg->spin_extra, sizeof(extra_copy) - 1);
        extra_copy[sizeof(extra_copy) - 1] = '\0';
        char *tok = strtok(extra_copy, " ");
        while (tok && na < 14)
        {
            args[na++] = tok;
            tok = strtok(NULL, " ");
        }
        args[na] = NULL;

        execv(SPIN_BIN, args);
        perror("execv spin");
        _exit(1);
    }

    close(pipefd[1]);

    uint64_t samples[MAX_SAMPLES];
    int n_samples = 0;
    char line[256];
    char log_path[512];
    FILE *log_fp = NULL;

    if (cfg->logdir[0] != '\0')
    {
        snprintf(log_path, sizeof(log_path), "%s/spin_%s_run%d.log",
                 cfg->logdir, cfg->label_slug, run_idx + 1);
        log_fp = fopen(log_path, "w");
        if (!log_fp)
            fprintf(stderr, "  [run %d] Aviso: não foi possível abrir log: %s\n",
                    run_idx + 1, log_path);
    }

    FILE *fp = fdopen(pipefd[0], "r");
    if (!fp)
        die("fdopen falhou");

    while (fgets(line, sizeof(line), fp) && n_samples < MAX_SAMPLES)
    {
        if (log_fp)
            fputs(line, log_fp);

        uint64_t v;
        if (parse_spin_line(line, &v))
            samples[n_samples++] = v;
    }
    fclose(fp);
    if (log_fp)
        fclose(log_fp);

    int status;
    waitpid(pid, &status, 0);

    if (n_samples == 0)
    {
        fprintf(stderr, "  [run %d] Nenhuma amostra coletada!\n", run_idx + 1);
        return 0.0;
    }

    int start = (n_samples > 1) ? 1 : 0;
    double sum = 0.0;
    for (int i = start; i < n_samples; i++)
        sum += (double)samples[i];
    return sum / (double)(n_samples - start);
}

static void compute_stats(const double *vals, int n,
                          double *mean, double *stdev)
{
    double s = 0.0;
    for (int i = 0; i < n; i++)
        s += vals[i];
    *mean = s / (double)n;

    double sq = 0.0;
    for (int i = 0; i < n; i++)
    {
        double d = vals[i] - *mean;
        sq += d * d;
    }
    *stdev = (n > 1) ? sqrt(sq / (double)(n - 1)) : 0.0;
}

static void print_text(const config_t *cfg,
                       const double *vals, int n,
                       double mean, double stdev)
{
    printf("\n=== %s ===\n", cfg->label);
    printf("  Rodadas   : %d\n", n);
    printf("  Segundos  : %d\n", cfg->seconds);
    if (cfg->nice_val != __INT_MAX__)
        printf("  Nice      : %+d\n", cfg->nice_val);
    for (int i = 0; i < n; i++)
        printf("  run %d     : %.0f /s\n", i + 1, vals[i]);
    printf("  Média     : %.0f /s\n", mean);
    printf("  Desvio DP : %.0f /s\n", stdev);
    printf("  CV        : %.2f%%\n",
           mean > 0.0 ? (stdev / mean) * 100.0 : 0.0);
}

static void print_json(const config_t *cfg,
                       const double *vals, int n,
                       double mean, double stdev)
{
    printf("{\n");
    printf("  \"label\": \"%s\",\n", cfg->label);
    printf("  \"runs\": %d,\n", n);
    printf("  \"seconds_per_run\": %d,\n", cfg->seconds);
    if (cfg->nice_val != __INT_MAX__)
        printf("  \"nice\": %d,\n", cfg->nice_val);
    printf("  \"samples\": [");
    for (int i = 0; i < n; i++)
        printf("%s%.0f", i ? ", " : "", vals[i]);
    printf("],\n");
    printf("  \"mean\": %.0f,\n", mean);
    printf("  \"stdev\": %.0f,\n", stdev);
    printf("  \"cv_pct\": %.4f\n", mean > 0.0 ? (stdev / mean) * 100.0 : 0.0);
    printf("}\n");
}

static void parse_args(int argc, char **argv, config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->runs = 3;
    cfg->seconds = 10;
    cfg->nice_val = __INT_MAX__;
    cfg->use_json = 0;
    cfg->spin_extra[0] = '\0';
    cfg->logdir[0] = '\0';
    strncpy(cfg->label, "unnamed", sizeof(cfg->label) - 1);

    for (int i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--label") && i + 1 < argc)
            strncpy(cfg->label, argv[++i], sizeof(cfg->label) - 1);
        else if (!strcmp(argv[i], "--runs") && i + 1 < argc)
            cfg->runs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc)
            cfg->seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nice") && i + 1 < argc)
            cfg->nice_val = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--json"))
            cfg->use_json = 1;
        else if (!strcmp(argv[i], "--logdir") && i + 1 < argc)
            strncpy(cfg->logdir, argv[++i], sizeof(cfg->logdir) - 1);
        else if (!strcmp(argv[i], "--spin-args") && i + 1 < argc)
            strncpy(cfg->spin_extra, argv[++i], sizeof(cfg->spin_extra) - 1);
        else
            usage(argv[0]);
    }

    if (cfg->runs < 1 || cfg->runs > MAX_RUNS)
        die("--runs deve ser entre 1 e %d", MAX_RUNS);
    if (cfg->seconds < 1)
        die("--seconds deve ser >= 1");

    cfg->label[sizeof(cfg->label) - 1] = '\0';
    cfg->spin_extra[sizeof(cfg->spin_extra) - 1] = '\0';
    cfg->logdir[sizeof(cfg->logdir) - 1] = '\0';
    slugify_label(cfg->label, cfg->label_slug, sizeof(cfg->label_slug));
}

int main(int argc, char **argv)
{
    config_t cfg;
    parse_args(argc, argv, &cfg);

    double vals[MAX_RUNS];

    if (!cfg.use_json)
        fprintf(stderr, "[bench] Iniciando cenário: %s (%d rodada(s), %ds cada)\n",
                cfg.label, cfg.runs, cfg.seconds);

    for (int r = 0; r < cfg.runs; r++)
    {
        if (!cfg.use_json)
            fprintf(stderr, "  Rodada %d/%d...\n", r + 1, cfg.runs);
        vals[r] = run_spin_once(&cfg, r);
    }

    double mean, stdev;
    compute_stats(vals, cfg.runs, &mean, &stdev);

    if (cfg.use_json)
        print_json(&cfg, vals, cfg.runs, mean, stdev);
    else
        print_text(&cfg, vals, cfg.runs, mean, stdev);

    return EXIT_SUCCESS;
}
