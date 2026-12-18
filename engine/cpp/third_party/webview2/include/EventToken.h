#pragma once
// Case shim for MinGW cross-builds on case-sensitive filesystems:
// the SDK header asks for "EventToken.h"; MinGW ships <eventtoken.h>
// with the same EventRegistrationToken definition.
#include <eventtoken.h>
