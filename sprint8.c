#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define VERSAO 1
#define MAX_SENSORES 10
#define MAX_LEITURAS 20
#define ADC_MAX 1023.0f

typedef struct {
    char id[32];
    float ganho, desvio, tMin, tMax;
} Sensor;

typedef struct {
    int idx, inst, bruto;
    float temp;
} Leitura;

void limpar_linha(char *s) {
    s[strcspn(s, "\r\n")] = '\0';
}

int carregar_sensores(Sensor s[]) {
    FILE *f = fopen("sensores.csv", "r");
    char buf[256];

    if (f == NULL || fgets(buf, sizeof(buf), f) == NULL) {
        if (f != NULL) fclose(f);
        fprintf(stderr, "Erro ao abrir ou ler sensores.csv\n");
        return -1;
    }

    limpar_linha(buf);
    if (strcmp(buf, "Nome,ganho,desvio,tMin,tMax") != 0) {
        fclose(f);
        fprintf(stderr, "Cabecalho invalido em sensores.csv\n");
        return -1;
    }

    int n = 0, linha = 1;
    while (fgets(buf, sizeof(buf), f) != NULL) {
        linha++;
        limpar_linha(buf);
        if (buf[0] == '\0' || n >= MAX_SENSORES) continue;

        char id[32], extra;
        float g, d, tmin, tmax;
        if (sscanf(buf, " %31[^,],%f,%f,%f,%f %c", id, &g, &d, &tmin, &tmax, &extra) != 5 || tmin > tmax) {
            fprintf(stderr, "Aviso: linha %d invalida em sensores.csv\n", linha);
            continue;
        }

        strcpy(s[n].id, id);
        s[n].ganho = g;
        s[n].desvio = d;
        s[n].tMin = tmin;
        s[n].tMax = tmax;
        n++;
    }
    fclose(f);

    if (n == 0) {
        fprintf(stderr, "Sem sensores validos em sensores.csv\n");
        return -1;
    }
    return n;
}

int buscar_sensor(const Sensor s[], int n, const char *id) {
    for (int i = 0; i < n; i++) {
        if (strcmp(s[i].id, id) == 0) return i;
    }
    return -1;
}

int duplicada(const Leitura l[], int n, int idx, int inst) {
    for (int i = 0; i < n; i++) {
        if (l[i].idx == idx && l[i].inst == inst) return 1;
    }
    return 0;
}

int ler_dados(FILE *fp, int modo_csv, const Sensor s[], int ns, Leitura l[]) {
    char buf[256];

    if (modo_csv) {
        if (fgets(buf, sizeof(buf), fp) == NULL) {
            fprintf(stderr, "Ficheiro de dados vazio\n");
            return -1;
        }
        limpar_linha(buf);
        if (strcmp(buf, "sensor,instante,valor") != 0) {
            fprintf(stderr, "Cabecalho invalido no ficheiro de dados\n");
            return -1;
        }
    }

    int reg = 0, cont = 0;
    while (cont < MAX_LEITURAS && fgets(buf, sizeof(buf), fp) != NULL) {
        limpar_linha(buf);
        if (buf[0] == '\0') continue;
        if (strcmp(buf, "FIM") == 0) break;

        char id[32], extra[32];
        int inst, val;

        /* 1. Extrai apenas o nome do sensor para verificar primeiro se existe */
        if (modo_csv) {
            if (strchr(buf, ',') == NULL || sscanf(buf, " %31[^,]", id) != 1) {
                printf("Linha invalida\n");
                continue;
            }
        } else {
            if (sscanf(buf, " %31s", id) != 1) {
                printf("Linha invalida\n");
                continue;
            }
        }

        int idx = buscar_sensor(s, ns, id);
        if (idx < 0) {
            printf("Sensor desconhecido\n");
            continue;
        }

        /* 2. Valida a estrutura completa da linha */
        int lidos;
        if (modo_csv) {
            lidos = sscanf(buf, " %31[^,],%d,%d%31s", id, &inst, &val, extra);
        } else {
            lidos = sscanf(buf, " %31s %d %d %31s", id, &inst, &val, extra);
        }

        if (lidos != 3) {
            printf("Linha invalida\n");
            continue;
        }

        if (duplicada(l, reg, idx, inst)) {
            printf("Linha duplicada (ignorada)\n");
            continue;
        }

        /* 3. Calcula temperatura e verifica gama (ambos contam para o limite de 20) */
        float temp = ((s[idx].ganho / ADC_MAX) * (float)val) + s[idx].desvio;
        cont++;

        if (temp < s[idx].tMin || temp > s[idx].tMax) {
            printf("Valor fora da gama\n");
            continue;
        }

        l[reg].idx = idx;
        l[reg].inst = inst;
        l[reg].bruto = val;
        l[reg].temp = temp;
        reg++;

        if (modo_csv) printf("[%s]: %.2f (t=%d)\n", s[idx].id, temp, inst);
        else printf("%.2f °C\n", temp);
    }
    return reg;
}

FILE *pedir_ficheiro(void) {
    char nome[256];
    while (1) {
        printf("Nome do ficheiro de dados: ");
        if (fgets(nome, sizeof(nome), stdin) == NULL) return NULL;
        limpar_linha(nome);

        FILE *f = fopen(nome, "r");
        if (f != NULL) return f;
        printf("Ficheiro inexistente. Tente novamente.\n");
    }
}

void relatorio(const Sensor s[], int ns, const Leitura l[], int n) {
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
    Sensor sensores[MAX_SENSORES];
    int ns = carregar_sensores(sensores);
    if (ns < 0) return 1;

    Leitura leituras[MAX_LEITURAS];
    int n = 0;

    if (VERSAO == 1) {
        n = ler_dados(stdin, 0, sensores, ns, leituras);
    } else {
        FILE *fp = NULL;
        if (VERSAO == 3 && argc >= 2) {
            fp = fopen(argv[1], "r");
        }
        if (fp == NULL) {
            fp = pedir_ficheiro();
        }
        if (fp == NULL) return 1;

        n = ler_dados(fp, 1, sensores, ns, leituras);
        fclose(fp);
    }

    if (n < 0) return 1;
    if (n == 0) {
        printf("Nenhuma temperatura valida foi registada.\n");
        return 0;
    }

    relatorio(sensores, ns, leituras, n);
    return 0;
}