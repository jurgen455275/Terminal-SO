#include "terminal.h"

// Fase 1: Simulación FIFO
void* hilo_fifo(void* arg) {
    Truck* camion = (Truck*)arg;
    struct timespec now;

    // 1. Llegada
    clock_gettime(CLOCK_MONOTONIC, &camion->t_llegada);
    camion->ref_llegada = camion->t_llegada; 
    camion->estado = LISTO;
    log_event(camion, "LISTO     ", "COLA     ", "Camión en cola de espera");

    // 3. Entrar a cola
    // PREVENCIÓN DE DEADLOCK (Regla 1): Orden fijo de adquisición. Se usa cola_mutex de forma independiente.
    pthread_mutex_lock(&term.cola_mutex);
    term.cola[term.cola_fin] = camion;
    term.cola_fin = (term.cola_fin + 1) % term.cola_cap;
    term.cola_size++;
    pthread_mutex_unlock(&term.cola_mutex);

    // 4. Esperar Semáforo 
    // PREVENCIÓN DE DEADLOCK (Regla 2): Se llama sem_wait sin sostener NINGÚN mutex.
    sem_wait(&term.muelles);

    // Al despertar (Sección Crítica inicia temporalmente)
    clock_gettime(CLOCK_MONOTONIC, &now);
    camion->t_inicio = now;
    camion->tiempo_espera = time_diff(camion->t_llegada, now);
    camion->estado = EJECUCION;

    // PREVENCIÓN DE DEADLOCK (Regla 3): Nunca mutex_lock dentro de SC.
    // El método log_event ejecuta un Trylock con backoff en lugar de bloquear incondicionalmente,
    // garantizando que si existieran interdependencias con otros registros concurrentes, no freezee la SC de un tajo.
    log_event(camion, "EJECUCION ", "MUELLE   ", "Inició carga total. T.Espera=%.3fs", camion->tiempo_espera);

    // 5. Simular carga
    usleep(camion->burst_total * 300000); 

    // 6. Liberar
    sem_post(&term.muelles);

    // 7. Fin
    clock_gettime(CLOCK_MONOTONIC, &now);
    camion->t_fin = now;
    camion->turnaround = time_diff(camion->ref_llegada, camion->t_fin);
    camion->estado = TERMINADO;

    log_event(camion, "TERMINADO ", "---------", "Carga completa. Turnaround=%.3fs", camion->turnaround);

    // Update global counter
    pthread_mutex_lock(&term.fin_mutex);
    term.camiones_terminados++;
    if (term.camiones_terminados == term.num_camiones) {
        pthread_cond_broadcast(&term.fin_cond);
    }
    pthread_mutex_unlock(&term.fin_mutex);

    pthread_exit(NULL);
    return NULL;
}


// Fase 2: Simulación Round Robin
void* hilo_rr(void* arg) {
    Truck* camion = (Truck*)arg;
    struct timespec now;

    // 1. Llegada original
    clock_gettime(CLOCK_MONOTONIC, &camion->t_llegada);
    camion->ref_llegada = camion->t_llegada; 
    camion->tiempo_espera = 0; 
    camion->estado = LISTO;
    
    log_event(camion, "LISTO     ", "COLA     ", "Camión en cola de espera (Llegada)");

    pthread_mutex_lock(&term.cola_mutex);
    term.cola[term.cola_fin] = camion;
    term.cola_fin = (term.cola_fin + 1) % term.cola_cap;
    term.cola_size++;
    pthread_mutex_unlock(&term.cola_mutex);

    int is_first = 1;

    // 2. Loop RR
    while (camion->burst_restante > 0) {
        // PREVENCIÓN DE DEADLOCK (Regla 2): Sincronizamos sin mutex en la espera del muelle
        sem_wait(&term.muelles);

        clock_gettime(CLOCK_MONOTONIC, &now);
        // Cada vez que toma muelle, acumula su tiempo de espera desde la última vez que entró en la cola
        double tiempo_esperado_este_ciclo = time_diff(camion->t_llegada, now);
        camion->tiempo_espera += tiempo_esperado_este_ciclo;

        if (is_first) {
            camion->t_inicio = now;
            is_first = 0;
        }

        int exec_time = (camion->burst_restante < term.quantum) ? camion->burst_restante : term.quantum;
        camion->estado = EJECUCION;
        
        log_event(camion, "EJECUCION ", "MUELLE   ", "Inició fragmento. T.Espera.Acum=%.3fs", camion->tiempo_espera);

        usleep(exec_time * 300000); 
        camion->burst_restante -= exec_time;

        sem_post(&term.muelles);

        // Si le sobra tiempo, regresa a lista
        if (camion->burst_restante > 0) {
            camion->estado = LISTO;
            clock_gettime(CLOCK_MONOTONIC, &camion->t_llegada); // Nuevo punto de partida para la próxima espera
            
            log_event(camion, "LISTO     ", "COLA     ", "Regresa a cola por preempción. Burst restante=%d", camion->burst_restante);
            
            pthread_mutex_lock(&term.cola_mutex);
            term.cola[term.cola_fin] = camion;
            term.cola_fin = (term.cola_fin + 1) % term.cola_cap;
            term.cola_size++;
            pthread_mutex_unlock(&term.cola_mutex);
        }
    }

    // 3. Fin de la simulación iterada
    clock_gettime(CLOCK_MONOTONIC, &now);
    camion->t_fin = now;
    camion->turnaround = time_diff(camion->ref_llegada, camion->t_fin);
    camion->estado = TERMINADO;

    log_event(camion, "TERMINADO ", "---------", "Carga finalizada por completo. Turnaround=%.3fs", camion->turnaround);

    pthread_mutex_lock(&term.fin_mutex);
    term.camiones_terminados++;
    if (term.camiones_terminados == term.num_camiones) {
        pthread_cond_broadcast(&term.fin_cond);
    }
    pthread_mutex_unlock(&term.fin_mutex);

    pthread_exit(NULL);
    return NULL;
}
