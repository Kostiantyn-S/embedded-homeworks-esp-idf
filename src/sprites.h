#pragma once

#include "ssd1306.h"

static const char *const d0[] = { "###", "#.#", "#.#", "#.#", "###" };
static const char *const d1[] = { ".#.", "##.", ".#.", ".#.", "###" };
static const char *const d2[] = { "###", "..#", "###", "#..", "###" };
static const char *const d3[] = { "###", "..#", "###", "..#", "###" };
static const char *const d4[] = { "#.#", "#.#", "###", "..#", "..#" };
static const char *const d5[] = { "###", "#..", "###", "..#", "###" };
static const char *const d6[] = { "###", "#..", "###", "#.#", "###" };
static const char *const d7[] = { "###", "..#", "..#", "..#", "..#" };
static const char *const d8[] = { "###", "#.#", "###", "#.#", "###" };
static const char *const d9[] = { "###", "#.#", "###", "..#", "###" };

static const sprite_t spr_digit[10] = {
    { d0, 3, 5 }, { d1, 3, 5 }, { d2, 3, 5 }, { d3, 3, 5 }, { d4, 3, 5 },
    { d5, 3, 5 }, { d6, 3, 5 }, { d7, 3, 5 }, { d8, 3, 5 }, { d9, 3, 5 },
};

static const char *const colon_rows[] = { "...", ".#.", "...", ".#.", "..." };
static const sprite_t spr_colon = { colon_rows, 3, 5 };

static const char *const minus_rows[] = { "...", "...", "###", "...", "..." };
static const sprite_t spr_minus = { minus_rows, 3, 5 };

/*------------------------------------------------------------------------*/

static const char *const lA[] = { ".#.", "#.#", "###", "#.#", "#.#" };
static const char *const lD[] = { "##.", "#.#", "#.#", "#.#", "##." };
static const char *const lE[] = { "###", "#..", "##.", "#..", "###" };
static const char *const lF[] = { "###", "#..", "##.", "#..", "#.." };
static const char *const lH[] = { "#.#", "#.#", "###", "#.#", "#.#" };
static const char *const lI[] = { "###", ".#.", ".#.", ".#.", "###" };
static const char *const lM[] = { "#.#", "###", "###", "#.#", "#.#" };
static const char *const lN[] = { "##.", "#.#", "#.#", "#.#", "#.#" };
static const char *const lO[] = { "###", "#.#", "#.#", "#.#", "###" };
static const char *const lR[] = { "##.", "#.#", "##.", "#.#", "#.#" };
static const char *const lS[] = { "###", "#..", "###", "..#", "###" };
static const char *const lT[] = { "###", ".#.", ".#.", ".#.", ".#." };
static const char *const lU[] = { "#.#", "#.#", "#.#", "#.#", "###" };
static const char *const lW[] = { "#.#", "#.#", "###", "###", "#.#" };

typedef struct { char ch; sprite_t spr; } letter_t;

static const letter_t spr_letters[] = {
    {'A', {lA, 3, 5}}, {'D', {lD, 3, 5}}, {'E', {lE, 3, 5}}, {'F', {lF, 3, 5}},
    {'H', {lH, 3, 5}}, {'I', {lI, 3, 5}}, {'M', {lM, 3, 5}}, {'N', {lN, 3, 5}},
    {'O', {lO, 3, 5}}, {'R', {lR, 3, 5}}, {'S', {lS, 3, 5}}, {'T', {lT, 3, 5}},
    {'U', {lU, 3, 5}}, {'W', {lW, 3, 5}},
};

static const char *const dot_rows[] = { ".", ".", ".", ".", "#" };
static const sprite_t spr_dot = { dot_rows, 1, 5 };

/*--------------------------------------------------------------*/

static const char *const space_rows[] = { "...", "...", "...", "...", "..." };
static const sprite_t spr_space = { space_rows, 3, 5 };