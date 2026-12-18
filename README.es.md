# not_ghost_system

[Guía de uso](docs/Guia.md) · [Cambios frente a la versión anterior](docs/Cambios.md)

> **Idioma:** [English](README.md) | Español

Sistema completo de **NPCs fantasma, vehículos fantasma y grabación/reproducción de escenas y killcams 100% client-side** para **SA-MP** y **open.mp** mediante **Pawn.RakNet** — **sin FCNPC** y **sin consumir slots reales del servidor**.

## Librerías incluidas

1. **`not_ghost_npc.inc`** — Motor base para crear y controlar jugadores fantasma (`Ghost:`) y vehículos fantasma (`GhostVehicle:`) mediante RPCs y paquetes crudos. Soporta visibilidad pública o privada por jugador (`ownerid`), espectador crudo y ocultación client-side de jugadores reales sin cambiar de virtual world.
2. **not_ghost_recorder.inc** gestiona sesiones de seguimiento y listas explícitas de participantes.
3. **not_ghost_storage.inc** implementa el diario NGR6, los segmentos y la validación.
4. **not_ghost_playback.inc** comparte el reproductor NGR6 entre vistas completas y parciales.

## Instalación

Copia los cuatro archivos .inc juntos en la ruta de includes del compilador. Crea la carpeta escribible scriptfiles/replays/ **antes de grabar**. Se necesitan a_samp, Pawn.RakNet y YSI y_malloc para importar archivos v5. Carga el plugin o componente compatible con tu servidor. Configura los defines opcionales antes de incluir el grabador.

```pawn
#include <a_samp>
#include <Pawn.RakNet>
#include <YSI_Coding/y_malloc>
#define RECORDING_SAVE_FOLDER "replays/"
#define PLAYBACK_TICK_INTERVAL 25
#include <not_ghost_npc>
#include <not_ghost_recorder>

new Recording:session = INVALID_RECORDING_ID;

stock BeginRound(playerid, const uniqueFile[])
{
    if (Recording_IsValid(session)) return 0;
    session = Recording_StartSession(uniqueFile);
    if (!Recording_AddPlayer(session, playerid))
    {
        if (Recording_IsValid(session)) Recording_Destroy(session);
        return 0;
    }
    return 1;
}

stock EndRound()
{
    if (!Recording_IsValid(session)) return 0;
    new bool:saved = Recording_Stop(session);
    Recording_Destroy(session);
    return _:saved;
}
```

## Sesiones y reproducción

- Recording_Start(playerid, true, filename) sigue las entradas y salidas de streaming de un jugador. Recording_StartSession(filename) comienza vacía. Usa Recording_AddPlayer, Recording_RemovePlayer, Recording_AddVehicle y Recording_RemoveVehicle para controlar sus miembros. Reutilizar un ID abre otro tramo. Cada nombre de archivo debe ser único y sin directorios.
- Con nombre, el archivo se escribe desde el principio y se conserva al destruir. Sin nombre se usa un archivo temporal. Para conservarlo, detén la captura y comprueba Recording_SaveToFile antes de destruir. La copia de exportación es síncrona. El nombre base y todos sus sufijos .000001, .000002 y sucesivos forman una unidad.
- Recording_Event(rec, code, data, size) admite códigos no negativos y hasta 64 celdas. NG_ON_EVENT, NG_ON_PACKET, NG_ON_PLAYBACK_END y NG_ON_ERROR permiten definir funciones propias. regression.pwn muestra sus firmas de reproducción. Los eventos de inventario usan código -796 en NG_ON_EVENT. Las llamadas de preparación de estado llevan priming=true. Evita modificar o destruir la sesión desde sus callbacks.
- Recording_Play(rec) difunde una grabación detenida. Recording_Play(rec, viewer) limita el destino. Recording_PlayRange(rec, inicioMs, finMs, viewer) y Recording_PlayRecent(rec, viewer, ms) permiten leer mientras se graba. Comprueba Recording_IsRangeActive antes de cambiar de cámara. Detén rangos con Recording_StopRange. Al terminar libera las sesiones con Recording_Destroy y al cerrar el modo llama a Recording_CloseAll.
- Recording_LoadFromFile(filename) comprueba el archivo. Usa Recording_LoadFromFile(filename, false, true) para validar por lotes con Recording_CheckLoad(rec, 4) desde un timer. Cero significa pendiente, uno listo y -1 fallo. Destruye los handles fallidos. La opción recover=true permite leer un prefijo de páginas válidas de v6. Recording_IsComplete queda en falso. Los archivos v5 se importan en RAM. Los getters de acceso aleatorio recorren el archivo v6 y conviene evitarlos en bucles por tick.

## Capacidad y pruebas

Las ocho familias son OnFoot, InCar, Passenger, Aim, Bullet, WeaponsUpdate, Unoccupied y Trailer. Se conserva el contenido original de cada actualización válida admitida, además del estado leído por Pawn.RakNet. Se excluyen paquetes no soportados, inválidos y entidades ajenas a la sesión. El orden dentro de cada sesión se conserva incluso cuando coinciden los milisegundos. La representación final también depende del cliente.

No hay máximo acumulado de frames. Los valores iniciales son 10 sesiones, 96 pistas activas por sesión, 20 lectores, 96 jugadores fantasma y 30 vehículos. Se requieren IDs virtuales libres. Cada página tiene 4096 celdas, la cola admite tres páginas y hay 16 puntos recientes de restauración por sesión. Los segmentos rotan a unos 512 MiB. El tiempo relativo usa milisegundos con signo, hasta aproximadamente 24.85 días por sesión. Controla espacio libre y retención. La cola se vacía por timer y puede escribir en el hilo principal si se llena. Una interrupción puede perder la cola y la última página sin confirmar.

Recording_GetStats informa registros recibidos, escritos, pendientes y fallidos, pico de datos en cola y mayor duración de escritura observada. Recording_GetRejected cuenta entradas descartadas por formato. Recording_GetSequence entrega las palabras alta y baja. Una escritura aceptada por el sistema no garantiza persistencia tras un fallo eléctrico.

Compila test.pwn como ejemplo. Para probar el recorrido completo usa regression.pwn en open.mp aislado con una plaza NPC disponible. Genera 24,000 actualizaciones y 240 marcadores, comprueba el orden y espera 24,452 registros con cero errores. Deja archivos regression_*.rec y sus segmentos en la carpeta de pruebas.

## Créditos

- Diseñado y desarrollado por **not**.
- Impulsado por **Pawn.RakNet** (urShadow) y **YSI `y_malloc`** (Y_Less).

## Licencia

Distribuido bajo la [Licencia MIT](LICENSE).
