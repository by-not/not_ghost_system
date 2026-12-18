# Guía de not_ghost_system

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

## Qué se graba

La sesión conserva el orden y los bytes de las actualizaciones válidas admitidas de OnFoot, InCar, Passenger, Aim, Bullet, WeaponsUpdate, Unoccupied y Trailer. Con un intervalo de 25 ms habría unas 40 actualizaciones por segundo para un flujo regular. La frecuencia real depende de lo que llegue al servidor. El intervalo de reproducción controla cuándo se procesa el diario.

## Integración en una partida

1. Crea una sesión con nombre único por partida mediante `Recording_StartSession`. Comprueba el identificador.
2. Añade y retira jugadores y vehículos conforme cambia la participación. Para marcadores o rondas, usa `Recording_Event` con códigos propios y hasta 64 celdas.
3. Para una repetición privada reciente usa `Recording_PlayRecent(rec, viewer, ms)`. Comprueba `Recording_IsRangeActive` antes de mover la cámara.
4. Comprueba el resultado de `Recording_Stop`. Para reproducir en privado usa `Recording_Play(rec, viewer)`. Libera la sesión al terminar con `Recording_Destroy` y llama a `Recording_CloseAll` al apagar.

Mantén las reglas, cámaras y decisiones de puntuación en el gamemode. En callbacks con `priming=true` se está preparando el estado. Evita otorgar recompensas al reproducir eventos.

## Recursos

[Ejemplo completo](https://github.com/by-not/not_ghost_system/blob/main/test.pwn) · [Referencia y configuración](https://github.com/by-not/not_ghost_system/blob/main/README.es.md) · [Prueba de regresión](https://github.com/by-not/not_ghost_system/blob/main/regression.pwn)
