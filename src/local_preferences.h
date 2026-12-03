#pragma once

struct NewsReadHistory;
extern NewsReadHistory newsReadHistory;

void loadUserState();
void persistUserState(bool checkpointWork = false);
