#ifndef RUNTIME_SPECTRAL_ROWS_H
#define RUNTIME_SPECTRAL_ROWS_H
/* Standalone CLI only. Exclusive end, native top-left film coordinates.
 * Zero end keeps ordinary rendering. Never inherited by band workers. */
typedef struct { int begin, end; } RuntimeSpectralRows;
extern _Thread_local RuntimeSpectralRows runtime_spectral_rows;
#endif
