#ifndef DIFFICULTY_H
#define DIFFICULTY_H

#include <stdbool.h>

#define DIFFICULTY_FACTS_MAX 5

typedef struct {
    const char *name;
    char value[8];
} DifficultyFact;

int difficulty_base(void);
bool difficulty_enemies_respawn(void);
int difficulty_incoming_percent(void);
int difficulty_outgoing_percent(void);
int difficulty_movement_percent(void);
int difficulty_ammo_multiplier(void);
int difficulty_describe(int difficulty, DifficultyFact facts[DIFFICULTY_FACTS_MAX]);

#endif
