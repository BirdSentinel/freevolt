//-----------------------------------------------------------------------------
// File: fr_system_file_io.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_FILE_IO_H
#define FR_SYSTEM_FILE_IO_H

// re-define fopen

#define fopen(_f, _m) BKK_fopen(_f, _m)

// prototypes

FILE* BKK_fopen(const char* filename, const char* mode);

#endif // FR_SYSTEM_FILE_IO_H
