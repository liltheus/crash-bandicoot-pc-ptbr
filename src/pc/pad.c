#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc/pad.h"

extern uint8_t keys[512];
extern SDL_Window *window;

typedef struct {
  SDL_Scancode scancode;
  uint32_t bits;
} sw_pad_mapping;

/* Teclado PT-BR amigavel via SDL_Scancode (imune a CapsLock, ABNT2 e truncamento de tecla):
 * Setas OU WASD = Mover, Z/Espaco = Pular (X),
 * X/Shift Esquerdo = Girar (Quadrado), C = Agachar (Bola), V = HUD (Triangulo),
 * Enter/NumEnter = Start, Backspace = Select, Q/E = L1/R1.
 */
static const sw_pad_mapping pad_mappings[] = {
  { .scancode = SDL_SCANCODE_BACKSPACE, .bits = PAD_SELECT   },
  { .scancode = SDL_SCANCODE_1,         .bits = PAD_L3       },
  { .scancode = SDL_SCANCODE_3,         .bits = PAD_R3       },
  { .scancode = SDL_SCANCODE_RETURN,    .bits = PAD_START    },
  { .scancode = SDL_SCANCODE_KP_ENTER,  .bits = PAD_START    },
  { .scancode = SDL_SCANCODE_UP,        .bits = PAD_UP       },
  { .scancode = SDL_SCANCODE_RIGHT,     .bits = PAD_RIGHT    },
  { .scancode = SDL_SCANCODE_DOWN,      .bits = PAD_DOWN     },
  { .scancode = SDL_SCANCODE_LEFT,      .bits = PAD_LEFT     },
  { .scancode = SDL_SCANCODE_W,         .bits = PAD_UP       },
  { .scancode = SDL_SCANCODE_D,         .bits = PAD_RIGHT    },
  { .scancode = SDL_SCANCODE_S,         .bits = PAD_DOWN     },
  { .scancode = SDL_SCANCODE_A,         .bits = PAD_LEFT     },
  { .scancode = SDL_SCANCODE_Q,         .bits = PAD_L1       },
  { .scancode = SDL_SCANCODE_E,         .bits = PAD_R1       },
  { .scancode = SDL_SCANCODE_V,         .bits = PAD_TRIANGLE },
  { .scancode = SDL_SCANCODE_C,         .bits = PAD_CIRCLE   },
  { .scancode = SDL_SCANCODE_Z,         .bits = PAD_CROSS    },
  { .scancode = SDL_SCANCODE_SPACE,     .bits = PAD_CROSS    },
  { .scancode = SDL_SCANCODE_X,         .bits = PAD_SQUARE   },
  { .scancode = SDL_SCANCODE_LSHIFT,    .bits = PAD_SQUARE   },
};

/* Suporte universal a controles (USB, Dock, 2.4GHz, Bluetooth, XInput, DirectInput, HIDAPI)
 * Abre TODOS os controles simultaneamente: SDL_GameController para mapeados (2300+ modelos via
 * gamecontrollerdb.txt + built-in) e SDL_Joystick bruto como fallback para genericos/adapters.
 */
#define MAX_DEVICES 16
#define STICK_DEADZONE 10000
#define TRIGGER_THRESHOLD 10000

typedef struct {
  int in_use;
  SDL_JoystickID instance_id;
  SDL_GameController *gc;
  SDL_Joystick *joy; /* usado apenas quando nao ha mapeamento GameController */
  Sint16 init_ax;
  Sint16 init_ay;
  int use_raw_axes;
} pad_device_t;

static pad_device_t devices[MAX_DEVICES] = { 0 };
static int pad_db_loaded = 0;

static void SwPadLoadMappings(void) {
  char *base_path;
  char db_path[1024];

  if (pad_db_loaded) return;
  pad_db_loaded = 1;

  base_path = SDL_GetBasePath();
  if (base_path) {
    snprintf(db_path, sizeof(db_path), "%sgamecontrollerdb.txt", base_path);
    SDL_GameControllerAddMappingsFromFile(db_path);
    SDL_free(base_path);
  }
  SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
}

static int SwPadHasInstance(SDL_JoystickID id) {
  int i;
  for (i = 0; i < MAX_DEVICES; i++) {
    if (devices[i].in_use && devices[i].instance_id == id)
      return 1;
  }
  return 0;
}

static void SwPadPruneDisconnected(void) {
  int i;
  for (i = 0; i < MAX_DEVICES; i++) {
    if (!devices[i].in_use) continue;
    if (devices[i].gc) {
      if (!SDL_GameControllerGetAttached(devices[i].gc)) {
        SDL_GameControllerClose(devices[i].gc);
        memset(&devices[i], 0, sizeof(devices[i]));
      }
    }
    else if (devices[i].joy) {
      if (!SDL_JoystickGetAttached(devices[i].joy)) {
        SDL_JoystickClose(devices[i].joy);
        memset(&devices[i], 0, sizeof(devices[i]));
      }
    }
  }
}

void SwPadRefresh(void) {
  int i, j, n;

  SwPadPruneDisconnected();
  n = SDL_NumJoysticks();
  for (i = 0; i < n; i++) {
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
    if (id < 0 || SwPadHasInstance(id))
      continue;

    /* Encontra slot livre */
    for (j = 0; j < MAX_DEVICES; j++) {
      if (!devices[j].in_use) break;
    }
    if (j >= MAX_DEVICES) break;

    if (SDL_IsGameController(i)) {
      SDL_GameController *gc = SDL_GameControllerOpen(i);
      if (gc) {
        devices[j].in_use = 1;
        devices[j].instance_id = id;
        devices[j].gc = gc;
        devices[j].joy = 0;
        continue;
      }
    }

    /* Fallback universal: qualquer controle USB / Dock / DirectInput / HID generico */
    SDL_Joystick *joy = SDL_JoystickOpen(i);
    if (joy) {
      /* Ignora dispositivos que nao tem nem botoes nem eixos (ex: sensores/hubs) */
      if (SDL_JoystickNumButtons(joy) == 0 && SDL_JoystickNumAxes(joy) == 0 && SDL_JoystickNumHats(joy) == 0) {
        SDL_JoystickClose(joy);
        continue;
      }
      devices[j].in_use = 1;
      devices[j].instance_id = id;
      devices[j].gc = 0;
      devices[j].joy = joy;
      devices[j].init_ax = 0;
      devices[j].init_ay = 0;
      devices[j].use_raw_axes = 0;
      if (SDL_JoystickNumAxes(joy) >= 2) {
        Sint16 ix = 0, iy = 0;
        SDL_JoystickGetAxisInitialState(joy, 0, &ix);
        SDL_JoystickGetAxisInitialState(joy, 1, &iy);
        /* Ignora eixos de sensores/gatilhos que repousam no extremo (+/-32767) */
        if (abs((int)ix) < 16000 && abs((int)iy) < 16000) {
          devices[j].init_ax = ix;
          devices[j].init_ay = iy;
          devices[j].use_raw_axes = 1;
        }
      }
    }
  }
}

void SwPadInit(void) {
  SwPadLoadMappings();
  SwPadRefresh();
}

void SwPadKill(void) {
  int i;
  for (i = 0; i < MAX_DEVICES; i++) {
    if (!devices[i].in_use) continue;
    if (devices[i].gc)
      SDL_GameControllerClose(devices[i].gc);
    if (devices[i].joy)
      SDL_JoystickClose(devices[i].joy);
    memset(&devices[i], 0, sizeof(devices[i]));
  }
}

int SwPadGetConnectedCount(void) {
  int i, count = 0;
  for (i = 0; i < MAX_DEVICES; i++) {
    if (devices[i].in_use) count++;
  }
  return count;
}

static uint32_t SwPadReadGameController(SDL_GameController *gc) {
  uint32_t held = 0;
  int lx, ly, lt, rt;

  if (!SDL_GameControllerGetAttached(gc))
    return 0;

  lx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
  ly = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
  lt = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
  rt = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);

  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_UP) || ly < -STICK_DEADZONE)
    held |= PAD_UP;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ly > STICK_DEADZONE)
    held |= PAD_DOWN;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || lx < -STICK_DEADZONE)
    held |= PAD_LEFT;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || lx > STICK_DEADZONE)
    held |= PAD_RIGHT;

  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A))
    held |= PAD_CROSS;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_X))
    held |= PAD_SQUARE;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B))
    held |= PAD_CIRCLE;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_Y))
    held |= PAD_TRIANGLE;

  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START))
    held |= PAD_START;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK))
    held |= PAD_SELECT;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))
    held |= PAD_L1;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
    held |= PAD_R1;
  if (lt > TRIGGER_THRESHOLD)
    held |= PAD_L2;
  if (rt > TRIGGER_THRESHOLD)
    held |= PAD_R2;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSTICK))
    held |= PAD_L3;
  if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSTICK))
    held |= PAD_R3;

  return held;
}

static uint32_t SwPadReadRawJoystick(const pad_device_t *dev) {
  SDL_Joystick *joy = dev->joy;
  uint32_t held = 0;
  int n_axes, n_hats, n_btns;

  if (!SDL_JoystickGetAttached(joy))
    return 0;

  n_hats = SDL_JoystickNumHats(joy);
  if (n_hats > 0) {
    Uint8 hat = SDL_JoystickGetHat(joy, 0);
    if (hat & SDL_HAT_UP)    held |= PAD_UP;
    if (hat & SDL_HAT_DOWN)  held |= PAD_DOWN;
    if (hat & SDL_HAT_LEFT)  held |= PAD_LEFT;
    if (hat & SDL_HAT_RIGHT) held |= PAD_RIGHT;
  }

  n_axes = SDL_JoystickNumAxes(joy);
  if (dev->use_raw_axes && n_axes >= 2) {
    int dx = (int)SDL_JoystickGetAxis(joy, 0) - (int)dev->init_ax;
    int dy = (int)SDL_JoystickGetAxis(joy, 1) - (int)dev->init_ay;
    if (dy < -STICK_DEADZONE) held |= PAD_UP;
    if (dy >  STICK_DEADZONE) held |= PAD_DOWN;
    if (dx < -STICK_DEADZONE) held |= PAD_LEFT;
    if (dx >  STICK_DEADZONE) held |= PAD_RIGHT;
  }

  /* Mapeamento padrao universal DirectInput / USB generico */
  n_btns = SDL_JoystickNumButtons(joy);
  if (n_btns > 0 && SDL_JoystickGetButton(joy, 0))  held |= PAD_CROSS;
  if (n_btns > 1 && SDL_JoystickGetButton(joy, 1))  held |= PAD_CIRCLE;
  if (n_btns > 2 && SDL_JoystickGetButton(joy, 2))  held |= PAD_SQUARE;
  if (n_btns > 3 && SDL_JoystickGetButton(joy, 3))  held |= PAD_TRIANGLE;
  if (n_btns > 4 && SDL_JoystickGetButton(joy, 4))  held |= PAD_L1;
  if (n_btns > 5 && SDL_JoystickGetButton(joy, 5))  held |= PAD_R1;
  if (n_btns > 6 && SDL_JoystickGetButton(joy, 6))  held |= PAD_L2;
  if (n_btns > 7 && SDL_JoystickGetButton(joy, 7))  held |= PAD_R2;
  if (n_btns > 8 && SDL_JoystickGetButton(joy, 8))  held |= PAD_SELECT;
  if (n_btns > 9 && SDL_JoystickGetButton(joy, 9))  held |= PAD_START;
  if (n_btns > 10 && SDL_JoystickGetButton(joy, 10)) held |= PAD_L3;
  if (n_btns > 11 && SDL_JoystickGetButton(joy, 11)) held |= PAD_R3;

  return held;
}

uint32_t SwPadRead(int idx) {
  uint32_t held;
  const Uint8 *kb;
  int i, count, numkeys = 0;

  held = 0;
  if (idx != 0) { return held; } /* player 1 */

  /* Teclado via SDL_GetKeyboardState (sem truncamento de codigo e sem tecla presa no Alt-Tab) */
  if (!window || (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
    kb = SDL_GetKeyboardState(&numkeys);
    count = (int)(sizeof(pad_mappings) / sizeof(sw_pad_mapping));
    for (i = 0; i < count; i++) {
      int sc = (int)pad_mappings[i].scancode;
      if (kb && sc >= 0 && sc < numkeys && kb[sc]) {
        held |= pad_mappings[i].bits;
      }
    }
  }

  /* Todos os controles conectados simultaneamente (USB, Dock, Bluetooth, XInput, DirectInput, HID) */
  SDL_GameControllerUpdate();
  SDL_JoystickUpdate();
  for (i = 0; i < MAX_DEVICES; i++) {
    if (!devices[i].in_use) continue;
    if (devices[i].gc)
      held |= SwPadReadGameController(devices[i].gc);
    else if (devices[i].joy)
      held |= SwPadReadRawJoystick(&devices[i]);
  }

  return (held << 16);
}
