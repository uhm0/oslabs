#ifndef C_KP_FLEET_H
#define C_KP_FLEET_H

typedef struct {
    int cells[100];
    int health[11];
    int left;
} Fleet;

void deploy(Fleet *fleet);
int coordinate(const char *s);
void render(const Fleet *fleet, int own, char *out);

#endif
