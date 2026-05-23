#ifndef EXEC_H
#define EXEC_H

#include "stdint.h"

// Launches a flat binary executable from TarFS
int run_program(const char* filename);

#endif