/*
 * pad_fix.c  Windows: keeps SDL from freezing as it opens a DirectInput pad that has rumble.
 *
 * SDL (3.4.22 and before) acquires such a pad to reset its rumble, lets it go and acquires it again. If DirectInput's
 * own thread is still busy with a report from the first time, each waits for the other for ever. SDL only does it when
 * the pad says it has force feedback. The game has no rumble, so DirectInput's answer to this process leaves that out.
 * SDL's main branch no longer acquires it twice: this can go once a release has that
 */

#ifdef _WIN32
#define DIRECTINPUT_VERSION 0x0800
#define INITGUID
#include <windows.h>
#include <dinput.h>

#include "pad_fix.h"
#include "naomi_host.h"

typedef HRESULT(WINAPI* GET_CAPS)(void* pad, DIDEVCAPS* caps);
typedef HRESULT(WINAPI* CREATE)(HINSTANCE, DWORD, REFIID, void**, IUnknown*);

static GET_CAPS caps_w, caps_a;

static HRESULT plain(HRESULT result, DIDEVCAPS* caps) {
    if (SUCCEEDED(result)) {
        caps->dwFlags &= ~(DWORD)DIDC_FORCEFEEDBACK;
    }
    return result;
}

static HRESULT WINAPI get_caps_w(void* pad, DIDEVCAPS* caps) {
    return plain(caps_w(pad, caps), caps);
}

static HRESULT WINAPI get_caps_a(void* pad, DIDEVCAPS* caps) {
    return plain(caps_a(pad, caps), caps);
}

/* every device of a kind has the one table of calls, so the keyboard's is the pads' too */
static int change(CREATE create, REFIID iid, GET_CAPS ours, GET_CAPS* was) {
    IDirectInput8W* input;      /* the A and W kinds' calls used here are the same */
    IDirectInputDevice8W* device;
    int done = 0;
    if (FAILED(create(GetModuleHandleW(NULL), DIRECTINPUT_VERSION, iid, (void**)&input, NULL))) {
        return 0;
    }
    if (SUCCEEDED(IDirectInput8_CreateDevice(input, &GUID_SysKeyboard, &device, NULL))) {
        GET_CAPS* at = (GET_CAPS*)&device->lpVtbl->GetCapabilities;
        DWORD old;
        if (*at != ours && VirtualProtect(at, sizeof *at, PAGE_READWRITE, &old)) {
            *was = *at;
            *at = ours;
            VirtualProtect(at, sizeof *at, old, &old);
            done = 1;
        }
        IDirectInputDevice8_Release(device);
    }
    IDirectInput8_Release(input);
    return done;
}

void pad_fix(void) {
    HMODULE dll = LoadLibraryExW(L"dinput8.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);     /* kept loaded */
    CREATE create = dll != NULL ? (CREATE)(void*)GetProcAddress(dll, "DirectInput8Create") : NULL;
    if (create == NULL || !change(create, &IID_IDirectInput8W, get_caps_w, &caps_w) ||
        !change(create, &IID_IDirectInput8A, get_caps_a, &caps_a)) {
        host_log("pads: DirectInput isn't as expected, so its pads are opened with their rumble");
    }
}
#endif
