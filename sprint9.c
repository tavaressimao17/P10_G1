#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define PASSO 2
#define ADC_MAX 1023.0f

typedef struct {
    char id[32];
    float ganho, desvio, tMin, tMax;
} Sensor;

typedef struct {
    int idx, inst, bruto;
    float temp;
} Leitura;

void limpar(char *s) {
    s[strcspn(s, "\r\n")] = '\0';
}

int buscar_sensor(const Sensor *s, int ns, const char *id) {
    for (int i = 0; i < ns; i++) {
        if (strcmp(s[i].id, id) == 0) return i;
    }
    return -1;
}

int duplicada(const Leitura *l, int n, int idx, int inst) {
    for (int i = 0; i < n; i++) {
        if (l[i].idx == idx && l[i].inst == inst) return 1;
    }
    return 0;
}

Sensor *carregar_sensores(int *ns) {
    FILE *f = fopen("sensores.csv", "r");
    char buf[256];
    if (!f || !fgets(buf, sizeof(buf), f)) {
        if (f) fclose(f);
        fprintf(stderr, "Erro ao abrir ou ler sensores.csv\n");
        return NULL;
    }
    limpar(buf);
    if (strcmp(buf, "Nome,ganho,desvio,tMin,tMax") != 0) {
        fprintf(stderr, "Cabecalho invalido em sensores.csv\n");
        fclose(f);
        return NULL;
    }

    int cap = 4, n = 0, linha = 1;
    Sensor *s = malloc(cap * sizeof(Sensor));
    if (!s) {
        fprintf(stderr, "Sem memoria para sensores\n");
        fclose(f);
        return NULL;
    }

    while (fgets(buf, sizeof(buf), f)) {
        linha++;
        limpar(buf);
        if (buf[0] == '\0') continue;

        char id[32], extra;
        float g, d, tmin, tmax;
        if (sscanf(buf, " %31[^,],%f,%f,%f,%f %c", id, &g, &d, &tmin, &tmax, &extra) != 5 || tmin > tmax) {
            fprintf(stderr, "Aviso: linha %d invalida em sensores.csv\n", linha);
            continue;
        }

        if (n == cap) {
            cap *= 2;
            Sensor *tmp = realloc(s, cap * sizeof(Sensor));
            if (!tmp) {
                fprintf(stderr, "Sem memoria para mais sensores\n");
                free(s);
                fclose(f);
                return NULL;
            }
            s = tmp;
        }
        strcpy(s[n].id, id);
        s[n].ganho = g; s[n].desvio = d; s[n].tMin = tmin; s[n].tMax = tmax;
        n++;
    }
    fclose(f);

    if (n == 0) {
        fprintf(stderr, "Sem sensores validos em sensores.csv\n");
        free(s);
        return NULL;
    }
    *ns = n;
    return s;
}

Leitura *ler_ficheiro(FILE *fp, const Sensor *s, int ns, Leitura *l, int *n, int *cap, int *erro) {
    char buf[256];
    *erro = 0;

    if (!fgets(buf, sizeof(buf), fp)) {
        fprintf(stderr, "Ficheiro de dados vazio\n");
        *erro = 1;
        return l;
    }
    limpar(buf);
    if (strcmp(buf, "sensor,instante,valor") != 0) {
        fprintf(stderr, "Cabecalho invalido no ficheiro de dados\n");
        *erro = 1;
        return l;
    }

    int cont = 0; /* Conta leituras válidas + fora da gama (para o Passo 1) */
    while (fgets(buf, sizeof(buf), fp)) {
        limpar(buf);
        if (buf[0] == '\0') continue;
        if (strcmp(buf, "FIM") == 0) break;

        #if PASSO == 1
        if (cont >= 20) break;
        #endif

        char id[32], extra[32];
        int inst, val;
        if (strchr(buf, ',') == NULL || sscanf(buf, " %31[^,]", id) != 1) {
            printf("Linha invalida\n");
            continue;
        }
        int idx = buscar_sensor(s, ns, id);
        if (idx < 0) {
            printf("Sensor desconhecido\n");
            continue;
        }
        if (sscanf(buf, " %31[^,],%d,%d%31s", id, &inst, &val, extra) != 3) {
            printf("Linha invalida\n");
            continue;
        }
        if (duplicada(l, *n, idx, inst)) {
            printf("Linha duplicada (ignorada)\n");
            continue;
        }

        float temp = ((s[idx].ganho / ADC_MAX) * (float)val) + s[idx].desvio;
        cont++;

        if (temp < s[idx].tMin || temp > s[idx].tMax) {
            printf("Valor fora da gama\n");
            continue;
        }

        if (*n == *cap) {
            int novo_cap = (*cap == 0) ? 8 : (*cap * 2);
            Leitura *tmp = realloc(l, novo_cap * sizeof(Leitura));
            if (!tmp) {
                fprintf(stderr, "Sem memoria para mais leituras\n");
                return l;
            }
            l = tmp;
            *cap = novo_cap;
        }

        l[*n] = (Leitura){idx, inst, val, temp};
        (*n)++;
        printf("[%s]: %.2f (t=%d)\n", s[idx].id, temp, inst);
    }
    return l;
}

FILE *pedir_ficheiro(void) {
    char nome[256];
    while (1) {
        printf("Nome do ficheiro de dados: ");
        if (!fgets(nome, sizeof(nome), stdin)) return NULL;
        limpar(nome);
        FILE *f = fopen(nome, "r");
        if (f) return f;
        printf("Ficheiro inexistente. Tente novamente.\n");
    }
}

void relatorio(const Sensor *s, int ns, const Leitura *l, int n) {
    printf("\n--- Lista de Leituras ---\n");
    for (int i = 0; i < n; i++) {
        printf("%s | t=%d | %d | %.2f °C\n", s[l[i].idx].id, l[i].inst, l[i].bruto, l[i].temp);
    }

    printf("\n--- Estatisticas por Sensor ---\n");
    for (int i = 0; i < ns; i++) {
        int c = 0, imin = 0, imax = 0;
        float min = 0, max = 0, soma = 0, sq = 0;
        for (int j = 0; j < n; j++) {
            if (l[j].idx == i) {
                float t = l[j].temp;
                if (c == 0 || t < min) { min = t; imin = l[j].inst; }
                if (c == 0 || t > max) { max = t; imax = l[j].inst; }
                soma += t;
                c++;
            }
        }
        if (c == 0) continue;
        float med = soma / (float)c;
        for (int j = 0; j < n; j++) {
            if (l[j].idx == i) {
                float d = l[j].temp - med;
                sq += d * d;
            }
        }
        printf("%s: n=%d | min=%.2f (t=%d) | max=%.2f (t=%d) | med=%.2f | dp=%.2f\n",
               s[i].id, c, min, imin, max, imax, med, sqrtf(sq / (float)c));
    }
}

int main(int argc, char *argv[]) {
    int ns = 0;
    Sensor *s = carregar_sensores(&ns);
    if (!s) return 1;

    Leitura *l = NULL;
    int n = 0, cap = 0, erro = 0;

    #if PASSO == 3
    int existentes = 0;
    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "r");
        if (!fp) {
            fprintf(stderr, "Aviso: ficheiro %s inexistente\n", argv[i]);
            continue;
        }
        existentes++;
        l = ler_ficheiro(fp, s, ns, l, &n, &cap, &erro);
        fclose(fp);
    }
    if (existentes == 0) {
        FILE *fp = pedir_ficheiro();
        if (!fp) { free(s); return 1; }
        l = ler_ficheiro(fp, s, ns, l, &n, &cap, &erro);
        fclose(fp);
        if (erro) { free(s); free(l); return 1; }
    }
    #else
    FILE *fp = NULL;
    if (argc >= 2) fp = fopen(argv[1], "r"); 
    if (!fp) fp = pedir_ficheiro();
    if (!fp) { free(s); return 1; }

    l = ler_ficheiro(fp, s, ns, l, &n, &cap, &erro);
    fclose(fp);
    if (erro) { free(s); free(l); return 1; }
    #endif

    if (n == 0) printf("Nenhuma temperatura valida foi registada.\n");
    else relatorio(s, ns, l, n);

    free(s);
    free(l);
    return 0;
}