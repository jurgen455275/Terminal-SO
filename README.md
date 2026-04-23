# Sistema de Gestión de una Terminal de Carga Automatizada

## Descripción del Sistema

Este proyecto es una simulación multi-hilo desarrollada para el curso EIF 212 Sistemas Operativos. Simula una terminal logística de carga donde múltiples procesos representan "Empresas de Transporte" que envían "Camiones" a cargar en muelles con capacidad limitada, utilizando hilos en POSIX y semáforos/mutexes.

El simulador implementa y contrasta la eficiencia de **dos algoritmos de planificación** resolviendo exactamente el mismo escenario:
1. **FIFO (First-In, First-Out):** Se asigna directamente a cada camión recién llegado tan pronto exista un muelle vacío, y no lo suelta hasta terminar de cargar.
2. **Round Robin:** Un algoritmo preventivo o desalojado. Asigna muelles durante un límite de tiempo denominado *Quantum*. Si el camión supera el quantum y no ha finalizado su carga, pierde la atención del muelle y regresa al final de la cola para ser atendido posteriormente.

Al finalizar ambas fases temporales, el programa recopila medidas y entrega un análisis observacional, mostrando el tiempo promedio de espera (Wait Time) y tiempo de entrega (Turnaround Time) computado en simulaciones con la escala de tiempo real (usleep).

## Requisitos y Compilación

- Sistema Operativo: Linux (se requiere soporte robusto de la librería `pthreads` y `lrt`).
- Compilador: `gcc`.

Para compilar el proyecto, utilice el `Makefile` suministrado que invoca GCC con los flags de protección y multihilo necesarios:

```bash
make all
```

## Ejecución

El programa exige los cuatro parámetros por línea de comandos utilizando etiquetas `getopt`. Para ejecutar una prueba por defecto (10 camiones, 3 empresas, 3 muelles, quantum de 3 u.t.), simplemente ejecute:

```bash
make run
```

O ejecútelo manualmente de manera directa de la siguiente forma:

```bash
./terminal -n <num_camiones> -e <num_empresas> -m <num_muelles> -q <quantum>
```

**Ejemplo específico:**
```bash
./terminal -n 12 -e 3 -m 3 -q 3
```

- `-n`: Número total de camiones (mínimo 2).
- `-e`: Entidades o Empresas logísticas.
- `-m`: Muelles funcionales manejados mediante un semáforo contador POSIX.
- `-q`: Quantum implementado para limitar el periodo máximo ininterrumpido en la modalidad de Round Robin.

## Archivos Generados

En la ruta actual se emitirán automáticamente tres archivos de suma importancia para la evidencia:
- `log_fifo.txt`: Registros cronometrados y formados por eventos bajo el protocolo de planificación FIFO.
- `log_rr.txt`: Los mismos eventos manejados pero bajo planificación Round Robin.
- `resultados.txt`: Tabla interactiva y observaciones tabuladas tras procesar todas las mediciones de la ejecución.

## Prevención de Condiciones de Carrera (Race Conditions) y Deadlocks

En este proyecto se implementaron las cinco reglas base documentadas directamente en el código para prevenir interbloqueos:

1. **Orden Fijo de Adquisición**: Siempre se adquiere primero `cola_mutex` antes de pedir cualquier otro seguro como `log_mutex`.
2. **Desacoplamiento sobre Variables Sincronizadas**: Ningún recurso bloqueante simple `pthread_mutex_lock()` encierra primitivas como una llamada directa a un `sem_wait()`. 
3. **Sección Crítica Limpia**: Evita pausas completas impuestas en mutex al invocar el bit de carga.
4. **Trylock Backoff Exponencial**: Las llamadas a rutinas sobreescritas (como el bloqueador central de `log_mutex`) no estancan el ciclo del sistema de primer instancia; recurren a `pthread_mutex_trylock()` y de ser necesario aumentan retardo multiplicativo en backoff para asegurar estabilidad y reportar como evento de tipo bloqueado en el buffer auxiliar.
5. **Liberación Exacta e Inversa**: Los mutex implicados se sueltan en la misma instancia y en caso de apilarse localmente se liberan en forma inversa para blindar los anillos de control.
