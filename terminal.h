#ifndef TERMINAL_H
#define TERMINAL_H

#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <getopt.h>
#include <string.h>
#include <stdarg.h>

/* ===== ESTRUCTURAS DE DATOS ===== */

typedef enum {
    NUEVO, LISTO, EJECUCION, BLOQUEADO, TERMINADO
} TruckState;

typedef struct {
    int id;
    int empresa_id;
    int prioridad;           // 1=alta, 2=media, 3=baja
    int burst_total;         // tiempo de carga total
    int burst_restante;      // para Round Robin
    TruckState estado;
    struct timespec t_llegada;
    struct timespec t_inicio; // primer instante en muelle
    struct timespec t_fin;
    double tiempo_espera;    // t_inicio - t_llegada (acumulado en RR)
    double turnaround;       // t_fin - ref_llegada
    struct timespec ref_llegada; // Momento de llegada original a la terminal
} Truck;

typedef struct {
    // Sincronización
    sem_t            muelles;
    pthread_mutex_t  log_mutex;
    pthread_mutex_t  cola_mutex;

    // Cola de planificación
    Truck**          cola;
    int              cola_cap;
    int              cola_frente;
    int              cola_fin;
    int              cola_size;

    // Configuración
    int              num_camiones;
    int              num_empresas;
    int              num_muelles;
    int              quantum;

    FILE*            log_file;
    int              algoritmo_actual; // 0 = FIFO, 1 = ROUND_ROBIN

    // Control
    int              camiones_terminados;
    pthread_mutex_t  fin_mutex;
    pthread_cond_t   fin_cond;
} Terminal;

// Globales compartidas
extern Terminal term;
extern unsigned int global_seed;
extern Truck** base_trucks;
extern Truck** fifo_trucks;
extern Truck** rr_trucks;

/* ===== FUNCIONES UTILITARIAS ===== */
double time_diff(struct timespec start, struct timespec end);
const char* val_prioridad(int p);
void log_event(Truck* camion, const char* state_str, const char* info_str, const char* desc_fmt, ...);
void init_terminal(int algoritmo);
void destroy_terminal();
void imprimir_tabla_resultados(FILE* out);

/* ===== HILOS DE EJECUCIÓN ===== */
void* hilo_fifo(void* arg);
void* hilo_rr(void* arg);

#endif // TERMINAL_H
