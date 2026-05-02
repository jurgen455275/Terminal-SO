/**
 * Sistema de Gestión de una Terminal de Carga Automatizada
 * Curso: EIF 212 Sistemas Operativos
 *
 * Implementación comparativa de algoritmos FIFO y Round Robin.
 * Tecnologías: C99/C11, pthreads, semáforos POSIX.
 */

#include "terminal.h"

// Definición de las variables globales declaradas en terminal.h
Terminal term;
unsigned int global_seed = 12345;
Truck** base_trucks = NULL;
Truck** fifo_trucks = NULL;
Truck** rr_trucks = NULL;

static long parse_long(const char* str, long min_val, long max_val, const char* opt_name) {
    char* endptr;
    long val = strtol(str, &endptr, 10);
    if (*endptr != '\0' || str == endptr || val < min_val || val > max_val) {
        fprintf(stderr, "Error: argumento '%s' para la opción %s es inválido. Debe estar entre %ld y %ld.\n", 
                str, opt_name, min_val, max_val);
        exit(1);
    }
    return val;
}

int main(int argc, char* argv[]) {
    int opt;
    term.num_camiones = 0;
    term.num_empresas = 0;
    term.num_muelles = 0;
    term.quantum = 0;

    // 1. Parsear los argumentos
    while ((opt = getopt(argc, argv, "n:e:m:q:")) != -1) {
        switch (opt) {
            case 'n': term.num_camiones = (int)parse_long(optarg, 2, 100000, "-n"); break;
            case 'e': term.num_empresas = (int)parse_long(optarg, 1, 10000, "-e"); break;
            case 'm': term.num_muelles = (int)parse_long(optarg, 1, 10000, "-m"); break;
            case 'q': term.quantum = (int)parse_long(optarg, 1, 10000, "-q"); break;
            case '?':
            default:
                fprintf(stderr, "Opción desconocida o falta argumento.\n");
                exit(1);
        }
    }

    if (term.num_camiones < 2 || term.num_empresas < 1 || term.num_muelles < 1 || term.quantum < 1) {
        fprintf(stderr, "Error de argumentos. Uso requerido:\n");
        fprintf(stderr, "  %s -n <num_camiones>=2 -e <num_empresas>=1 -m <num_muelles>=1 -q <quantum>=1\n", argv[0]);
        exit(1);
    }

    // 2. Arrays Dinámicos para almacenar en base original y pregenerar los datos
    base_trucks = malloc(term.num_camiones * sizeof(Truck*));
    if (!base_trucks) { perror("malloc base_trucks falló"); exit(1); }

    for (int i = 0; i < term.num_camiones; i++) {
        base_trucks[i] = malloc(sizeof(Truck));
        if (!base_trucks[i]) { perror("malloc base_trucks[i] falló"); exit(1); }
        base_trucks[i]->id = i + 1;
        base_trucks[i]->empresa_id = (i % term.num_empresas) + 1;
        base_trucks[i]->prioridad = (rand_r(&global_seed) % 3) + 1;
        base_trucks[i]->burst_total = (rand_r(&global_seed) % 10) + 1;
        base_trucks[i]->burst_restante = base_trucks[i]->burst_total;
        base_trucks[i]->estado = NUEVO;
    }

    // 3. Imprimir Tabla de Datos de Entrada
    printf("=== DATOS DE ENTRADA ===\n");
    printf("Camiones: %d  |  Empresas: %d  |  Muelles: %d  |  Quantum RR: %d\n", 
           term.num_camiones, term.num_empresas, term.num_muelles, term.quantum);
    printf("+--------+-----------+----------+-----------+\n");
    printf("| Camión | Empresa   | Burst    | Prioridad |\n");
    printf("+--------+-----------+----------+-----------+\n");
    for (int i = 0; i < term.num_camiones; i++) {
        printf("| CAM-%02d | EMP-%02d    | %-8d | %-9s |\n", 
               base_trucks[i]->id, 
               base_trucks[i]->empresa_id, 
               base_trucks[i]->burst_total, 
               val_prioridad(base_trucks[i]->prioridad));
    }
    printf("+--------+-----------+----------+-----------+\n\n");


    /* ============================ */
    /*        FASE 1: FIFO          */
    /* ============================ */
    printf("Iniciando Fase 1: FIFO... (Consulte log_fifo.txt)\n");
    fifo_trucks = malloc(term.num_camiones * sizeof(Truck*));
    if (!fifo_trucks) { perror("malloc fifo_trucks falló"); exit(1); }
    for (int i = 0; i < term.num_camiones; i++) {
        fifo_trucks[i] = malloc(sizeof(Truck));
        if (!fifo_trucks[i]) { perror("malloc fifo_trucks[i] falló"); exit(1); }
        memcpy(fifo_trucks[i], base_trucks[i], sizeof(Truck));
    }

    init_terminal(0);
    
    pthread_t* tid_fifo = malloc(term.num_camiones * sizeof(pthread_t));
    if (!tid_fifo) { perror("malloc tid_fifo falló"); exit(1); }
    for (int i = 0; i < term.num_camiones; i++) {
        if (pthread_create(&tid_fifo[i], NULL, hilo_fifo, fifo_trucks[i]) != 0) {
            perror("Error al crear hilo FIFO"); exit(1);
        }
    }
    for (int i = 0; i < term.num_camiones; i++) {
        pthread_join(tid_fifo[i], NULL);
    }
    
    destroy_terminal();
    free(tid_fifo);
    printf("Fase 1 completada.\n\n");

    /* ============================ */
    /*      FASE 2: ROUND ROBIN     */
    /* ============================ */
    printf("Iniciando Fase 2: ROUND ROBIN... (Consulte log_rr.txt)\n");
    rr_trucks = malloc(term.num_camiones * sizeof(Truck*));
    if (!rr_trucks) { perror("malloc rr_trucks falló"); exit(1); }
    for (int i = 0; i < term.num_camiones; i++) {
        rr_trucks[i] = malloc(sizeof(Truck));
        if (!rr_trucks[i]) { perror("malloc rr_trucks[i] falló"); exit(1); }
        memcpy(rr_trucks[i], base_trucks[i], sizeof(Truck));
    }

    init_terminal(1);
    
    pthread_t* tid_rr = malloc(term.num_camiones * sizeof(pthread_t));
    if (!tid_rr) { perror("malloc tid_rr falló"); exit(1); }
    for (int i = 0; i < term.num_camiones; i++) {
        if (pthread_create(&tid_rr[i], NULL, hilo_rr, rr_trucks[i]) != 0) {
            perror("Error al crear hilo RR"); exit(1);
        }
    }
    for (int i = 0; i < term.num_camiones; i++) {
        pthread_join(tid_rr[i], NULL);
    }

    destroy_terminal();
    free(tid_rr);
    printf("Fase 2 completada.\n\n");


    /* ============================ */
    /*   TABLA COMPARATIVA FINAL    */
    /* ============================ */
    
    FILE* res_file = fopen("resultados.txt", "w");
    if (!res_file) { perror("fopen resultados"); exit(1); }

    imprimir_tabla_resultados(stdout);
    imprimir_tabla_resultados(res_file);
    fclose(res_file);
    
    printf("Los resultados han sido guardados en 'resultados.txt'.\n");

    /* Limpieza estricta de memoria */
    for (int i = 0; i < term.num_camiones; i++) {
        free(base_trucks[i]);
        free(fifo_trucks[i]);
        free(rr_trucks[i]);
    }
    free(base_trucks);
    free(fifo_trucks);
    free(rr_trucks);

    return 0;
}
