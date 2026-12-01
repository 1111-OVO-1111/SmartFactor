#ifndef CURTAINSTATE_H
#define CURTAINSTATE_H

void setCurtainAutoEnabled(bool enabled);
bool isCurtainAutoEnabled();

bool controlCurtainAutomatically(int angle);
bool controlCurtainManually(int angle);

#endif // CURTAINSTATE_H
