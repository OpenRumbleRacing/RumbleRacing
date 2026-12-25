/*
 * This file declares the function that removes a message from the mail list of an actor. The
 * actor modules call this function after they process a message.
 */

#ifndef UACTBASE_H
#define UACTBASE_H
#include "types.h"

#include "ukernel.h"

void UActBase_DeleteMail(Actor *actor, s32 slot);
void ActBase_InitModule(void);
void ActBase_CloseModule(void);

#endif
