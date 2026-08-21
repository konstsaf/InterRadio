#pragma once

#include <Arduino.h>

struct Station
{
    int number;
    char style[64];
    char url[192];
    char name[192];
};

bool stationsBegin();
bool stationsReloadFromFile();

void stationsUploadBegin();
void stationsUploadWrite(const uint8_t* data, size_t len);
bool stationsUploadEnd();
void stationsUploadAbort();

int stationsGetTotalCount();
const Station* stationsGet(int index);

int stationsGetStyleCount();
const char* stationsGetStyleName(int index);

int stationsGetCountForStyle(int styleIndex);
const Station* stationsGetForStyle(int styleIndex, int filteredIndex);
const char* stationsGetNameForStyle(int styleIndex, int filteredIndex);
