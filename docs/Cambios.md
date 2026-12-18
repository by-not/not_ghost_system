# Cambios en not_ghost_system

Versión anterior [6020ead](https://github.com/by-not/not_ghost_system/tree/6020eadf1fd16a53de8ceb11c9b537784368f667). [Comparar con main](https://github.com/by-not/not_ghost_system/compare/6020eadf1fd16a53de8ceb11c9b537784368f667...main).

- NGR6 sustituye el límite acumulado de 10,000 frames por entidad por un diario de páginas en disco. Los segmentos rotan aproximadamente cada 512 MiB.
- El reproductor admite sesiones con participantes explícitos, intervalos y vistas recientes durante la captura. Se añadieron validación por lotes, recuperación parcial y estadísticas de escritura.
- Los archivos v5 se importan en RAM. Conserva copias antes de migrar.

## Migración y prueba

Instala juntos los cuatro archivos `.inc` y crea `scriptfiles/replays/` con permisos de escritura. Conserva el archivo base y todos sus sufijos numerados. Ejecuta `regression.pwn` en open.mp aislado con una plaza NPC libre. El resultado esperado es 24,452 registros y cero errores.

## Límites operativos

Vigila `Recording_GetStats`, `Recording_GetRejected` y el espacio libre. La cola de tres páginas se vacía mediante un temporizador. Las escrituras todavía pueden bloquear el hilo principal. Los archivos se guardan sin compresión. Los IDs virtuales, las pistas activas y el reloj relativo de unos 24.85 días siguen siendo límites de la sesión.

Si se interrumpe la escritura, la recuperación puede leer el prefijo válido de NGR6. Consulta `Recording_IsComplete` antes de considerar íntegra una repetición. Los datos pendientes pueden perderse.
