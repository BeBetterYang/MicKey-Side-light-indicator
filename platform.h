#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define _WIN32_WINNT 0x0a00
#define WINVER 0x0a00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <dbt.h>
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
}
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <mmsystem.h>
#include <tlhelp32.h>
#include <strsafe.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
