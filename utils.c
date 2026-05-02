#include "terminal.h"

// Calcula la diferencia de tiempo en segundos
double time_diff(struct timespec start, struct timespec end) {
    return (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
}

// Convertir estado a texto
const char* val_prioridad(int p) {
    if (p == 1) return "Alta";
    if (p == 2) return "Media";
    return "Baja";
}

// Función centralizada para log (Thread-safe, con prevención de deadlock)
void log_event(Truck* camion, const char* state_str, const char* info_str, const char* desc_fmt, ...) {
    char time_str[32];
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm* tm_info = localtime(&ts.tv_sec);
    snprintf(time_str, sizeof(time_str), "[%02d:%02d:%02d.%03ld]", 
             tm_info->tm_hour, tm_info->tm_min, tm_info->tm_sec, ts.tv_nsec / 1000000);

    char desc_buf[256];
    va_list args;
    va_start(args, desc_fmt);
    vsnprintf(desc_buf, sizeof(desc_buf), desc_fmt, args);
    va_end(args);

    char log_line[512];
    snprintf(log_line, sizeof(log_line), "%s [CAM-%02d] [EMP-%02d] [%-10s] [%-9s] %s\n", 
             time_str, camion->id, camion->empresa_id, state_str, info_str, desc_buf);

    int intentos = 0;
    int f_bloqueado = 0;
    
    // PREVENCIÓN DE DEADLOCK (Regla 4): 
    // Usar pthread_mutex_trylock() con backoff exponencial para el log_mutex y 
    // detectar el estado BLOQUEADO de manera elegante sin congelar el sistema de lleno.
    while (pthread_mutex_trylock(&term.log_mutex) != 0) {
        if (intentos == 0) {
            camion->estado = BLOQUEADO;
            f_bloqueado = 1;
        }
        intentos++;
        usleep(1000 * (1 << intentos)); // backoff: 2ms, 4ms, 8ms, 16ms...
        if (intentos >= 5) break; 
    }
    
    // Si a pesar del backoff sigue ocupado, hacemos espera bloqueante final
    if (intentos >= 5) {
        pthread_mutex_lock(&term.log_mutex);
    }

    // Reportamos si hubo que esperar
    if (f_bloqueado) {
        fprintf(term.log_file, "%s [CAM-%02d] [EMP-%02d] [%-10s] [%-9s] Hilo retenido %d intentos antes de adquirir log_mutex\n",
                time_str, camion->id, camion->empresa_id, "BLOQUEADO ", "---------", intentos);
    }

    fprintf(term.log_file, "%s", log_line);
    fflush(term.log_file);
    
    // PREVENCIÓN DE DEADLOCK (Regla 5): 
    // Se asegura de liberar siempre el recurso asegurado.
    pthread_mutex_unlock(&term.log_mutex);
}

// Inicializar la terminal para la fase dada
void init_terminal(int algoritmo) {
    if (sem_init(&term.muelles, 0, term.num_muelles) != 0) { perror("sem_init"); exit(1); }
    if (pthread_mutex_init(&term.log_mutex, NULL) != 0) { perror("mutex_init"); exit(1); }
    if (pthread_mutex_init(&term.cola_mutex, NULL) != 0) { perror("mutex_init"); exit(1); }
    if (pthread_mutex_init(&term.fin_mutex, NULL) != 0) { perror("mutex_init"); exit(1); }
    if (pthread_cond_init(&term.fin_cond, NULL) != 0) { perror("cond_init"); exit(1); }
    
    term.algoritmo_actual = algoritmo;
    term.camiones_terminados = 0;

    term.cola_cap = term.num_camiones;
    term.cola = malloc(term.cola_cap * sizeof(Truck*));
    if (!term.cola) { perror("malloc term.cola falló"); exit(1); }
    term.cola_frente = 0;
    term.cola_fin = 0;
    term.cola_size = 0;

    const char* filename = (algoritmo == 0) ? "log_fifo.txt" : "log_rr.txt";
    term.log_file = fopen(filename, "w");
    if (!term.log_file) { perror("fopen log_file"); exit(1); }

    time_t rawt;
    struct tm* ti;
    time(&rawt);
    ti = localtime(&rawt);
    char time_s[64];
    strftime(time_s, sizeof(time_s), "%Y-%m-%d %H:%M:%S", ti);

    fprintf(term.log_file, "============================================================\n");
    fprintf(term.log_file, "LOG DE OPERACIONES - ALGORITMO: %s\n", algoritmo == 0 ? "FIFO" : "ROUND ROBIN");
    fprintf(term.log_file, "Camiones: %d | Empresas: %d | Muelles: %d\n", term.num_camiones, term.num_empresas, term.num_muelles);
    fprintf(term.log_file, "Inicio: %s\n", time_s);
    if (algoritmo == 1) fprintf(term.log_file, "Quantum: %d\n", term.quantum);
    fprintf(term.log_file, "============================================================\n");
    fflush(term.log_file);
}

// Destruir recursos de la fase
void destroy_terminal() {
    fclose(term.log_file);
    free(term.cola);
    sem_destroy(&term.muelles);
    pthread_mutex_destroy(&term.log_mutex);
    pthread_mutex_destroy(&term.cola_mutex);
    pthread_mutex_destroy(&term.fin_mutex);
    pthread_cond_destroy(&term.fin_cond);
}

void imprimir_tabla_resultados(FILE* out) {
    double fesp = 0, fturn = 0;
    double rresp = 0, rrturn = 0;
    
    for (int i = 0; i < term.num_camiones; i++) {
        fesp += fifo_trucks[i]->tiempo_espera;
        fturn += fifo_trucks[i]->turnaround;
        rresp += rr_trucks[i]->tiempo_espera;
        rrturn += rr_trucks[i]->turnaround;
    }
    fesp /= term.num_camiones;
    fturn /= term.num_camiones;
    rresp /= term.num_camiones;
    rrturn /= term.num_camiones;

    fprintf(out, "╔════════════════════════════════════════════════════════════════════════╗\n");
    fprintf(out, "║          ANÁLISIS COMPARATIVO DE ALGORITMOS DE PLANIFICACIÓN           ║\n");
    fprintf(out, "╠════════════════════════════════════════════════════════════════════════╣\n");
    fprintf(out, "║  Parámetros: N=%-3d camiones | E=%-2d empresas | M=%-2d muelles | Q=%-3d    ║\n", term.num_camiones, term.num_empresas, term.num_muelles, term.quantum);
    fprintf(out, "╠════════╦═══════════╦═══════╦══════════════════╦════════════════════════╣\n");
    fprintf(out, "║ Camión ║  Empresa  ║ Burst ║       FIFO       ║       Round Robin      ║\n");
    fprintf(out, "║        ║           ║       ║  Esp.  |  Turn.  ║   Esp.   |   Turn.   ║\n");
    fprintf(out, "╠════════╬═══════════╬═══════╬══════════════════╬════════════════════════╣\n");

    for (int i = 0; i < term.num_camiones; i++) {
        fprintf(out, "║ CAM-%02d ║  EMP-%02d   ║   %-2d  ║ %6.2f | %7.2f ║  %6.2f  | %8.2f  ║\n",
                base_trucks[i]->id, base_trucks[i]->empresa_id, base_trucks[i]->burst_total,
                fifo_trucks[i]->tiempo_espera, fifo_trucks[i]->turnaround,
                rr_trucks[i]->tiempo_espera, rr_trucks[i]->turnaround);
    }
    fprintf(out, "╠════════╬═══════════╬═══════╬══════════════════╬════════════════════════╣\n");
    fprintf(out, "║ PROM.  ║           ║       ║ %6.2f | %7.2f ║  %6.2f  | %8.2f  ║\n", fesp, fturn, rresp, rrturn);
    fprintf(out, "╚════════╩═══════════╩═══════╩══════════════════╩════════════════════════╝\n\n");

    const char* winner = (fesp < rresp) ? "FIFO" : "Round Robin";
    double diff_pct = 0.0;
    if (fesp < rresp && rresp > 0) {
        diff_pct = ((rresp - fesp) / rresp) * 100.0;
    } else if (rresp <= fesp && fesp > 0) {
        diff_pct = ((fesp - rresp) / fesp) * 100.0;
    }

    fprintf(out, "OBSERVACIONES:\n");
    fprintf(out, "- FIFO: Tiempo espera promedio = %.2fs. Susceptible al efecto convoy\n", fesp);
    fprintf(out, "  (camiones con burst alto bloquean a los de burst bajo).\n");
    fprintf(out, "- Round Robin (Q=%d): Tiempo espera promedio = %.2fs. Mayor equidad pero\n", term.quantum, rresp);
    fprintf(out, "  N cambios de contexto adicionales que fragmentan el uso del muelle.\n");
    fprintf(out, "- Algoritmo más eficiente para esta iteración: %s con un %.1f%%\n", winner, diff_pct);
    fprintf(out, "  menos tiempo de espera promedio.\n");
}
