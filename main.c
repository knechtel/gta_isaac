/*
 * CIDADE LIVRE - mini jogo de mundo aberto em C (SDL2 + OpenGL 1.x)
 *
 * Controles:
 *   W/S ............ andar / acelerar e re
 *   A/D ............ andar de lado (a pe) / virar (no carro)
 *   Mouse / setas .. girar o personagem
 *   Shift .......... correr
 *   Clique / Espaco  atirar (a pe) | Espaco = freio de mao (no carro)
 *   E .............. entrar / sair do carro mais proximo
 *   Garagem ........ A/D trocar carro, W/S cor, Enter comecar
 *   No mar ......... a pe voce nada (Shift = bracada forte, gasta folego)
 *                    cuidado com os tubaroes! (de para atirar neles da areia)
 *   Parceiro ....... o mascote da abertura te segue, nada junto e anda de carona
 *                    (os tubaroes tambem atacam ele; se pegarem, ele volta depois)
 *   Jetski ......... na beira da praia (pontos azul-claros no mapa); E para subir, ate nadando
 *   Relogio ........ o jogo comeca as 21h (noite); 1 hora = 30 s, o dia amanhece e anoitece
 *   Tab ............ soltar / prender o mouse
 *   Esc ............ sair
 */
#include <SDL2/SDL.h>
#include <GL/gl.h>
#include <GL/glu.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define W 1280
#define H 720
#define N 6                 /* quarteiroes por lado */
#define CELL 60.0f          /* distancia entre ruas */
#define ROAD 16.0f          /* largura da rua */
#define LANE 3.5f           /* deslocamento da faixa */
#define WORLD (N * CELL)
#define MAXB 900
#define MAXCARS 48
#define MAXPEDS 60
#define MAXBUL 160
#define MAXPART 800
#define MAXPICK 12
#define NTRAFFIC 18
#define PI 3.14159265f
/* arredores: praia a leste, deserto ao sul */
#define EDGE (WORLD + ROAD / 2)      /* fim da cidade */
#define SHORE (EDGE + 75)            /* linha do mar */
#define SEA_LIM (SHORE + 12)         /* ate onde o carro entra na agua */
#define SWIM_AT (SHORE + 4)          /* daqui pra frente o jogador nada */
#define SWIM_LIM (SHORE + 150)       /* ate onde da pra nadar */
#define BUOY_X (SHORE + 70)          /* linha de boias */
#define DESERT_END (EDGE + 230)      /* fim do deserto (mesas de pedra) */
#define HWY_X (3 * CELL)             /* rodovia do deserto */
#define DROAD_Z (EDGE + 110)         /* estrada deserto -> praia */
#define DRW 12.0f                    /* largura das estradas de fora */
#define NSUN 16
#define NSHARK 4
#define SHARK_MINX (SHORE + 10)      /* tubarao nao entra no raso */

/* ------------------------------------------------------------------ tipos */
typedef struct { float x0, z0, x1, z1, h, r, g, b; int kind; } Building;
/* kind: 0 predio, 1 arvore, 2 palmeira, 3 guarda-sol, 4 cacto, 5 rocha, 6 quiosque, 7 posto, 8 bomba */
enum { K_PREDIO, K_ARVORE, K_PALMEIRA, K_GUARDASOL, K_CACTO, K_ROCHA, K_QUIOSQUE, K_POSTO, K_BOMBA };

enum { CAR_CIVIL, CAR_POLICE };
enum { AI_NONE, AI_TRAFFIC, AI_POLICE, AI_PLAYER };

typedef struct {
    int active, type, ai, dir, nx, nz, direct, model, rainbow;
    float x, z, a, speed, hp, maxHp, r, g, b;
    float blockedT, ignoreT, wreck, shootT, stuckT, roadT, lastX, lastZ;
} Car;

typedef struct {
    int active, alive, bi, bj, corner, cw;
    float x, z, a, anim, deadT, fleeT;
    float sr, sg, sb, pr, pg, pb;
} Ped;

typedef struct { int active, fromPlayer; float x, y, z, vx, vz, life; } Bullet;
typedef struct { int active; float x, y, z, vx, vy, vz, life, r, g, b, size; } Part;
typedef struct { int active, kind; float x, z; } Pickup; /* 0 dinheiro, 1 vida */

static Building bl[MAXB];
static int nb;
static int isPark[N][N];
static struct { float x, z, a, sr, sg, sb; } sun[NSUN]; /* banhistas tomando sol */
static int zone = -1;
typedef struct {
    int state;                  /* 0 patrulha, 1 caca, 2 recua, 3 morto */
    float x, z, a, speed, tx, tz, cd, lunge, hp, t, deadT;
} Shark;
static Shark sharks[NSHARK];
static void drawMascot(float wave, float bob, float walk, float amp, int waving);
static Car cars[MAXCARS];
static Ped peds[MAXPEDS];
static Bullet buls[MAXBUL];
static Part parts[MAXPART];
static Pickup picks[MAXPICK];

static struct {
    float x, z, a, hp, anim, cd, deadT, bustT, wantedT, hurtT, stam, drownT;
    int money, inCar, wanted, crime, dead, swim;
} P;
/* parceiro: o mascote de blocos da abertura acompanha o jogador */
static struct { float x, z, a, anim, amp, idleT, waveT, stuckT, lastX, lastZ, hp, deadT, hurtT; int inCar, swim, dead; } B;

static int mState;               /* 0 = buscar encomenda, 1 = entregar */
static float mX, mZ, dX, dZ, mTime;
static char msg[128];
static float msgT, gtime, policeSpawnT, hintT = 14.0f;
static GLuint cityList, nightList;
/* ciclo dia/noite: o jogo comeca as 21h; 1 hora do jogo = 30 s reais */
#define HOUR_SECS 30.0f
static float clockH = 21.0f;
static float dayL = 0, duskL = 0;    /* 0 noite .. 1 dia; brilho do por/nascer do sol */
#define MAXLAMP 120
static float lampX[MAXLAMP], lampZ[MAXLAMP];
static int nLamp;
static float camX, camY = 6, camZ, camA;
static int winW = W, winH = H;
static float HW = W, HH = H;   /* tamanho logico do HUD */

static const int DX[4] = {1, 0, -1, 0}, DZ[4] = {0, 1, 0, -1};

/* ------------------------------------------------------------- modelos de carro */
enum { M_SEDAN, M_ESPORTIVO, M_MUSCLE, M_PICAPE, M_SUV, M_FUSCA, M_JETSKI, NMODELS };
#define NGARAGE (M_FUSCA + 1)   /* o jetski fica na praia, nao na garagem */
#define NJET 4
#define JET_MINX (SHORE - 1.5f)  /* jetski nao sobe na areia */
typedef struct {
    const char *name, *desc;
    float len, wid, hgt, cabH, cabZ, cabL; /* forma */
    float top, acc, turn, hp;              /* desempenho */
} CarModel;
static const CarModel MODELS[NMODELS] = {
    {"SEDAN",     "EQUILIBRADO PARA O DIA A DIA",  4.4f, 2.00f, 0.70f, 0.50f, -0.25f, 2.3f, 48, 30, 2.1f, 100},
    {"ESPORTIVO", "RAPIDO E AGIL, MAS FRAGIL",     4.5f, 2.05f, 0.48f, 0.40f, -0.45f, 1.8f, 62, 42, 2.5f, 70},
    {"MUSCLE",    "MUITA POTENCIA, POUCO CONTROLE", 4.8f, 2.10f, 0.62f, 0.42f, -0.60f, 1.9f, 57, 40, 1.75f, 110},
    {"PICAPE",    "LENTA, MAS AGUENTA PANCADA",    5.0f, 2.10f, 0.80f, 0.60f,  0.55f, 1.6f, 42, 25, 1.9f, 170},
    {"SUV",       "ROBUSTO E ESTAVEL",             4.7f, 2.15f, 0.85f, 0.65f, -0.35f, 3.1f, 45, 28, 1.95f, 145},
    {"FUSCA",     "PEQUENO, CHARMOSO E VALENTE",   4.0f, 1.85f, 0.55f, 0.55f, -0.25f, 1.9f, 40, 25, 2.45f, 95},
    {"JETSKI",    "SO ANDA NA AGUA",               3.0f, 1.2f,  0.5f,  0.3f,   0.0f,  0.8f, 46, 34, 2.7f, 80},
};
static const float CARCOL[][3] = {{0.85f, 0.1f, 0.1f}, {0.1f, 0.3f, 0.85f}, {0.95f, 0.8f, 0.1f}, {0.1f, 0.6f, 0.2f},
                                  {0.92f, 0.92f, 0.92f}, {0.13f, 0.13f, 0.13f}, {0.95f, 0.45f, 0.1f}, {0.55f, 0.2f, 0.65f},
                                  {0.9f, 0.15f, 0.5f}, {0.2f, 0.75f, 0.8f}};
#define NCOLORS ((int)(sizeof CARCOL / sizeof CARCOL[0]))
#define RAINBOW NCOLORS            /* opcao extra da garagem: pintura arco-iris */
#define NGCOLORS (NCOLORS + 1)
/* cor do arco-iris: matiz 0..1 -> rgb */
static void hue2rgb(float h, float *r, float *g, float *b) {
    h = (h - floorf(h)) * 6;
    int i = (int)h; float f = h - i, q = 1 - f;
    switch (i % 6) {
    case 0: *r = 1; *g = f; *b = 0; break;
    case 1: *r = q; *g = 1; *b = 0; break;
    case 2: *r = 0; *g = 1; *b = f; break;
    case 3: *r = 0; *g = q; *b = 1; break;
    case 4: *r = f; *g = 0; *b = 1; break;
    default: *r = 1; *g = 0; *b = q; break;
    }
}

static int inGarage = 1, gModel = 0, gColor = 0, myCar = -1;
static float introT = 0;            /* abertura com o mascote; acaba em INTRO_LEN */
static int introPoof = 0;
#define INTRO_LEN 5.0f

/* ------------------------------------------------------------- utilidades */
static float frand(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }
static float wrapA(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float dist2(float ax, float az, float bx, float bz) { float x = ax - bx, z = az - bz; return sqrtf(x * x + z * z); }
static void say(const char *s) { snprintf(msg, sizeof msg, "%s", s); msgT = 3.0f; }

static float groundY(float x, float z) {
    if (x < 0 || z < 0 || x > WORLD || z > WORLD) return 0;
    float u = fmodf(x, CELL), v = fmodf(z, CELL);
    if (u > ROAD / 2 && u < CELL - ROAD / 2 && v > ROAD / 2 && v < CELL - ROAD / 2) return 0.25f;
    return 0;
}

static int validDir(int i, int j, int d) {
    int a = i + DX[d], b = j + DZ[d];
    return a >= 0 && a <= N && b >= 0 && b <= N;
}

/* regiao: 0 cidade, 1 praia, 2 deserto */
static int region(float x, float z) { return x > EDGE ? 1 : z > EDGE ? 2 : 0; }
static int onOutRoad(float x, float z, float m) {
    float h = DRW / 2 + m;
    if (fabsf(x - HWY_X) < h && z > EDGE - 1 && z < DESERT_END - 15 + m) return 1;
    if (fabsf(z - DROAD_Z) < h && x > -ROAD / 2 && x < EDGE + 32 + m) return 1;
    if (x > EDGE + 4 - m && x < EDGE + 32 + m && fabsf(z - DROAD_Z) < 14 + m) return 1; /* estacionamento da praia */
    return 0;
}
/* piso: 0 asfalto, 1 areia da praia, 2 areia do deserto, 3 agua */
static int surface(float x, float z) {
    if (x > SHORE) return 3;
    if (x <= EDGE && z <= EDGE) return 0;
    if (onOutRoad(x, z, 0)) return 0;
    return x > EDGE ? 1 : 2;
}

/* empurra um circulo para fora dos predios e das bordas; retorna 1 se colidiu */
static int pushOut(float *x, float *z, float r) {
    int hit = 0;
    for (int i = 0; i < nb; i++) {
        Building *b = &bl[i];
        float cx = fmaxf(b->x0, fminf(*x, b->x1)), cz = fmaxf(b->z0, fminf(*z, b->z1));
        float dx = *x - cx, dz = *z - cz, d2 = dx * dx + dz * dz;
        if (d2 < r * r) {
            hit = 1;
            if (d2 > 1e-6f) {
                float d = sqrtf(d2);
                *x = cx + dx / d * r; *z = cz + dz / d * r;
            } else {
                float l = *x - b->x0, rr = b->x1 - *x, t = *z - b->z0, bt = b->z1 - *z;
                float m = fminf(fminf(l, rr), fminf(t, bt));
                if (m == l) *x = b->x0 - r; else if (m == rr) *x = b->x1 + r;
                else if (m == t) *z = b->z0 - r; else *z = b->z1 + r;
            }
        }
    }
    float lo = -ROAD / 2 + r;
    float sl = (x == &P.x || x == &B.x) ? SWIM_LIM : SEA_LIM; /* so gente a pe (e jetski) vai para o fundo */
    for (int i = 0; i < MAXCARS; i++) if (x == &cars[i].x && cars[i].model == M_JETSKI) {
        sl = SWIM_LIM;
        if (*x < JET_MINX) { *x = JET_MINX; hit = 1; }
    }
    if (*x < lo) { *x = lo; hit = 1; } if (*x > sl - r) { *x = sl - r; hit = 1; }
    if (*z < lo) { *z = lo; hit = 1; } if (*z > DESERT_END - r) { *z = DESERT_END - r; hit = 1; }
    return hit;
}

static int insideBuilding(float x, float y, float z) {
    for (int i = 0; i < nb; i++) {
        Building *b = &bl[i];
        float h = b->kind == K_ARVORE ? 5.5f : b->kind == K_GUARDASOL ? 0 : b->h;
        if (x > b->x0 && x < b->x1 && z > b->z0 && z < b->z1 && y < h) return 1;
    }
    return 0;
}

/* --------------------------------------------------------------- desenho */
static void box(float x0, float y0, float z0, float x1, float y1, float z1) {
    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);  glVertex3f(x0, y1, z0); glVertex3f(x0, y1, z1); glVertex3f(x1, y1, z1); glVertex3f(x1, y1, z0);
    glNormal3f(0, -1, 0); glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
    glNormal3f(1, 0, 0);  glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); glVertex3f(x1, y0, z1);
    glNormal3f(-1, 0, 0); glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1); glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
    glNormal3f(0, 0, 1);  glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glNormal3f(0, 0, -1); glVertex3f(x0, y0, z0); glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y0, z0);
    glEnd();
}
static void cbox(float cx, float cy, float cz, float sx, float sy, float sz) {
    box(cx - sx / 2, cy - sy / 2, cz - sz / 2, cx + sx / 2, cy + sy / 2, cz + sz / 2);
}
static void quadY(float x0, float z0, float x1, float z1, float y) {
    glBegin(GL_QUADS); glNormal3f(0, 1, 0);
    glVertex3f(x0, y, z0); glVertex3f(x0, y, z1); glVertex3f(x1, y, z1); glVertex3f(x1, y, z0);
    glEnd();
}

/* chao grande em ladrilhos (a neblina e calculada por vertice) */
static void quadT(float x0, float z0, float x1, float z1, float y) {
    const float st = 30;
    for (float x = x0; x < x1; x += st)
        for (float z = z0; z < z1; z += st) quadY(x, z, fminf(x + st, x1), fminf(z + st, z1), y);
}

static void drawHuman(float x, float z, float a, float anim, float sr, float sg, float sb,
                      float pr, float pg, float pb, int dead) {
    glPushMatrix();
    glTranslatef(x, groundY(x, z), z);
    glRotatef(a * 57.29578f, 0, 1, 0);
    if (dead) { glTranslatef(0, 0.2f, 0); glRotatef(-90, 1, 0, 0); }
    float sw = dead ? 0 : sinf(anim) * 0.6f;
    for (int s = -1; s <= 1; s += 2) {           /* pernas */
        glPushMatrix(); glTranslatef(0.17f * s, 0.9f, 0); glRotatef(sw * s * 57.3f, 1, 0, 0);
        glColor3f(pr, pg, pb); cbox(0, -0.45f, 0, 0.24f, 0.9f, 0.26f);
        glColor3f(0.12f, 0.1f, 0.08f); cbox(0, -0.86f, 0.05f, 0.26f, 0.12f, 0.36f);
        glPopMatrix();
    }
    glColor3f(sr, sg, sb); cbox(0, 1.25f, 0, 0.6f, 0.72f, 0.34f); /* tronco */
    for (int s = -1; s <= 1; s += 2) {           /* bracos */
        glPushMatrix(); glTranslatef(0.4f * s, 1.55f, 0); glRotatef(-sw * s * 57.3f, 1, 0, 0);
        glColor3f(sr, sg, sb); cbox(0, -0.3f, 0, 0.18f, 0.6f, 0.18f);
        glColor3f(0.9f, 0.72f, 0.55f); cbox(0, -0.68f, 0, 0.16f, 0.16f, 0.16f);
        glPopMatrix();
    }
    glColor3f(0.9f, 0.72f, 0.55f); cbox(0, 1.82f, 0, 0.36f, 0.38f, 0.36f); /* cabeca */
    glColor3f(0.2f, 0.13f, 0.08f); cbox(0, 2.02f, -0.02f, 0.38f, 0.08f, 0.4f); /* cabelo */
    glPopMatrix();
}

/* nadador de brucos: corpo deitado logo abaixo da agua, bracos em crawl */
/* ----------------------------------------------------------------- ondas */
#define WAVE_K (2 * PI / 14.0f)    /* comprimento de onda 14 m */
#define WAVE_W 2.2f                /* velocidade angular (ondas vindo pra praia) */
static float wavePhase(float x, float z) { return WAVE_K * (x - SHORE) + WAVE_W * gtime + 0.6f * sinf(z * 0.035f); }
/* altura da agua: cresce perto da arrebentacao, zera na areia e some longe */
static float waveH(float x, float z) {
    float d = x - SHORE;
    if (d <= 0) return 0;
    float amp = fminf(1, d / 6) * (d < 25 ? 0.55f : 0.55f - fminf(0.3f, (d - 25) * 0.004f));
    if (d > 120) amp *= fmaxf(0, 1 - (d - 120) / 40);
    float c = (sinf(wavePhase(x, z)) + 1) * 0.5f;
    float h = amp * (c * c * 2 - 0.6f);                                  /* cristas pontudas */
    h += 0.12f * fminf(1, d / 10) * sinf(0.31f * x + 0.4f * z - 1.3f * gtime) * (d > 120 ? fmaxf(0, 1 - (d - 120) / 40) : 1);
    return h;
}
/* quanto a agua sobe na areia (vai e volta) */
static float swash(float z) { return 2.6f + 2.6f * sinf(WAVE_W * 0.5f * gtime + z * 0.05f); }

static void drawSwimmer(float x, float z, float a, float anim, float moving) {
    glPushMatrix();
    glTranslatef(x, (moving ? -0.05f : -0.42f) + 0.06f * sinf(anim * 2) + waveH(x, z), z);
    glRotatef(a * 57.29578f, 0, 1, 0);
    glRotatef(moving ? 78 : 25, 1, 0, 0);      /* parado fica mais em pe, boiando */
    glTranslatef(0, -1.25f, 0);
    for (int s = -1; s <= 1; s += 2) {          /* pernas batendo */
        glPushMatrix(); glTranslatef(0.17f * s, 0.9f, 0); glRotatef(sinf(anim * 3 + s) * 20, 1, 0, 0);
        glColor3f(0.2f, 0.3f, 0.6f); cbox(0, -0.45f, 0, 0.24f, 0.9f, 0.26f);
        glPopMatrix();
    }
    glColor3f(0.95f, 0.95f, 0.95f); cbox(0, 1.25f, 0, 0.6f, 0.72f, 0.34f);
    for (int s = -1; s <= 1; s += 2) {          /* bracos girando */
        glPushMatrix(); glTranslatef(0.4f * s, 1.55f, 0);
        glRotatef(moving ? (anim * 57.3f * 1.6f + (s > 0 ? 180 : 0)) : sinf(anim + s) * 40, 1, 0, 0);
        glColor3f(0.9f, 0.72f, 0.55f); cbox(0, 0.32f, 0, 0.17f, 0.7f, 0.17f);
        glPopMatrix();
    }
    glColor3f(0.9f, 0.72f, 0.55f); cbox(0, 1.82f, 0, 0.36f, 0.38f, 0.36f);
    glColor3f(0.2f, 0.13f, 0.08f); cbox(0, 2.02f, -0.02f, 0.38f, 0.08f, 0.4f);
    glPopMatrix();
}

static void drawCar(Car *c);
static void drawJetski(Car *c) {
    float k = c->wreck > 0 ? 0.15f : 1.0f, r = c->r * k, g = c->g * k, b = c->b * k;
    float fx = sinf(c->a), fz = cosf(c->a);
    float hf = waveH(c->x + fx * 1.3f, c->z + fz * 1.3f), hb = waveH(c->x - fx * 1.3f, c->z - fz * 1.3f);
    float y = (hf + hb) / 2 - 0.15f, pitch = atan2f(hf - hb, 2.6f) * 57.29578f;
    if (c->speed > 15) pitch -= fminf(8, (c->speed - 15) * 0.4f);   /* empina o bico em alta */
    glPushMatrix();
    glTranslatef(c->x, y, c->z);
    glRotatef(c->a * 57.29578f, 0, 1, 0);
    glRotatef(pitch, 1, 0, 0);
    glColor3f(0.95f * k, 0.95f * k, 0.95f * k);
    cbox(0, 0.3f, -0.2f, 1.1f, 0.45f, 2.4f);                           /* casco */
    cbox(0, 0.32f, 1.15f, 0.8f, 0.38f, 0.5f);                          /* bico */
    cbox(0, 0.36f, 1.5f, 0.45f, 0.28f, 0.35f);
    glColor3f(r, g, b);
    cbox(0, 0.56f, 0.2f, 1.0f, 0.2f, 1.6f);                            /* carenagem colorida */
    cbox(0.56f, 0.32f, -0.2f, 0.03f, 0.12f, 2.2f); cbox(-0.56f, 0.32f, -0.2f, 0.03f, 0.12f, 2.2f); /* faixas */
    glColor3f(0.1f, 0.1f, 0.12f);
    cbox(0, 0.72f, -0.45f, 0.5f, 0.16f, 1.2f);                         /* banco */
    cbox(0, 0.9f, 0.75f, 0.12f, 0.45f, 0.12f);                         /* coluna do guidao */
    cbox(0, 1.12f, 0.75f, 0.9f, 0.08f, 0.1f);                          /* guidao */
    glColor3f(0.3f, 0.6f, 0.9f); cbox(0, 0.72f, 0.95f, 0.6f, 0.08f, 0.25f); /* para-brisa */
    glPopMatrix();
}

static void drawCar(Car *c) {
    if (c->model == M_JETSKI) { drawJetski(c); return; }
    const CarModel *m = &MODELS[c->model];
    float k = c->wreck > 0 ? 0.15f : 1.0f;
    float L = m->len, Wd = m->wid, bot = 0.4f, top = bot + m->hgt;
    float hl = L / 2, hw = Wd / 2, cabTop = top + m->cabH;
    glPushMatrix();
    glTranslatef(c->x, groundY(c->x, c->z), c->z);
    glRotatef(c->a * 57.29578f, 0, 1, 0);
    float r = c->r * k, g = c->g * k, b = c->b * k;
    if (c->rainbow && c->wreck <= 0) {               /* a pintura troca de cor sem parar */
        hue2rgb(gtime * 0.25f + c->x * 0.004f, &r, &g, &b);
        r = 0.25f + 0.75f * r; g = 0.25f + 0.75f * g; b = 0.25f + 0.75f * b;
    }
    glColor3f(r, g, b);
    if (c->model == M_FUSCA) {
        /* carroceria arredondada feita de degraus */
        float fz = L * 0.32f;                                       /* eixo das rodas */
        cbox(0, bot + 0.28f, 0, Wd * 0.8f, 0.5f, L * 0.92f);          /* base */
        for (int sz = -1; sz <= 1; sz += 2) {                       /* paralamas redondos */
            for (int sx = -1; sx <= 1; sx += 2) {
                cbox(sx * (hw - 0.17f), bot + 0.32f, sz * fz, 0.42f, 0.5f, 1.2f);
                cbox(sx * (hw - 0.17f), bot + 0.62f, sz * fz, 0.38f, 0.15f, 0.8f);
            }
        }
        /* capo na frente, caindo em degraus */
        cbox(0, bot + 0.62f, 0.95f, Wd * 0.62f, 0.25f, 1.0f);
        cbox(0, bot + 0.55f, 1.6f, Wd * 0.55f, 0.2f, 0.5f);
        /* traseira arredondada (motor) */
        cbox(0, bot + 0.65f, -1.15f, Wd * 0.66f, 0.3f, 0.9f);
        cbox(0, bot + 0.55f, -1.7f, Wd * 0.55f, 0.2f, 0.4f);
        glColor3f(0.1f, 0.1f, 0.1f);                                /* grade do motor */
        for (int k = 0; k < 3; k++) cbox(0, bot + 0.45f + k * 0.08f, -1.91f, 0.5f, 0.03f, 0.02f);
    } else if (c->model == M_PICAPE) {
        /* cabine/capo cheio na frente, cacamba aberta atras */
        float bedZ = m->cabZ - m->cabL / 2;
        box(-hw, bot, bedZ, hw, top, hl);
        box(-hw, bot, -hl, hw, bot + 0.25f, bedZ);                 /* assoalho */
        box(-hw, bot, -hl, -hw + 0.15f, top + 0.1f, bedZ);         /* laterais */
        box(hw - 0.15f, bot, -hl, hw, top + 0.1f, bedZ);
        box(-hw, bot, -hl, hw, top + 0.1f, -hl + 0.15f);           /* tampa */
    } else {
        cbox(0, (bot + top) / 2, 0, Wd, m->hgt, L);
    }
    if (c->rainbow && c->wreck <= 0) {               /* faixas do arco-iris nas laterais */
        static const float rb[6][3] = {{0.95f, 0.1f, 0.1f}, {1, 0.55f, 0.05f}, {1, 0.92f, 0.1f},
                                       {0.15f, 0.8f, 0.25f}, {0.15f, 0.4f, 0.95f}, {0.55f, 0.2f, 0.8f}};
        float sw = c->model == M_FUSCA ? Wd * 0.8f + 0.02f : Wd + 0.02f;
        float y0 = bot + 0.06f, bh = (m->hgt - 0.12f) / 6, sl = L * (c->model == M_FUSCA ? 0.45f : 0.8f);
        for (int i = 0; i < 6; i++) {
            glColor3f(rb[i][0], rb[i][1], rb[i][2]);
            cbox(0, y0 + bh * (5 - i) + bh / 2, 0, sw, bh, sl);
        }
        glColor3f(r, g, b);
    }
    if (c->type == CAR_POLICE && c->wreck <= 0) {
        glColor3f(0.08f, 0.1f, 0.25f); cbox(0, bot + m->hgt * 0.45f, 0, Wd + 0.02f, 0.3f, L * 0.5f); /* faixa */
    }
    if (c->model == M_MUSCLE && c->wreck <= 0) {                   /* faixas de corrida + tomada de ar */
        glColor3f(0.95f, 0.95f, 0.95f);
        box(-0.42f, top, -hl, -0.2f, top + 0.02f, hl);
        box(0.2f, top, -hl, 0.42f, top + 0.02f, hl);
        glColor3f(0.08f, 0.08f, 0.08f); cbox(0, top + 0.12f, 1.3f, 0.7f, 0.22f, 0.9f);
    }
    if (c->model == M_FUSCA) {                                     /* cupula */
        glColor3f(0.12f * k + 0.05f, 0.16f * k + 0.05f, 0.22f * k + 0.05f);
        cbox(0, top + 0.3f, m->cabZ, Wd * 0.72f, 0.55f, m->cabL);
        cbox(0, top + 0.12f, m->cabZ, Wd * 0.78f, 0.25f, m->cabL + 0.5f);
        glColor3f(r, g, b);
        cbox(0, top + 0.62f, m->cabZ - 0.05f, Wd * 0.68f, 0.12f, m->cabL * 0.85f);
        cbox(0, top + 0.7f, m->cabZ - 0.05f, Wd * 0.55f, 0.08f, m->cabL * 0.6f);
        cbox(0, top + 0.3f, m->cabZ, Wd * 0.725f, 0.06f, m->cabL + 0.02f);  /* frisos entre os vidros */
        glColor3f(0.75f * k + 0.1f, 0.75f * k + 0.1f, 0.78f * k + 0.1f);     /* para-choques cromados */
        cbox(0, bot + 0.15f, hl - 0.05f, Wd * 0.85f, 0.12f, 0.12f);
        cbox(0, bot + 0.15f, -hl + 0.05f, Wd * 0.85f, 0.12f, 0.12f);
        glColor3f(0.08f, 0.08f, 0.08f);                                      /* estribo */
        cbox(hw - 0.15f, bot + 0.05f, 0, 0.3f, 0.06f, L * 0.3f); cbox(-hw + 0.15f, bot + 0.05f, 0, 0.3f, 0.06f, L * 0.3f);
    } else {
    glColor3f(0.12f * k + 0.05f, 0.16f * k + 0.05f, 0.22f * k + 0.05f);
    cbox(0, top + m->cabH / 2, m->cabZ, Wd * 0.92f, m->cabH, m->cabL);  /* vidros */
    glColor3f(r, g, b); cbox(0, cabTop + 0.04f, m->cabZ - 0.05f, Wd * 0.9f, 0.1f, m->cabL * 0.9f); /* teto */
    }
    if (c->rainbow && c->wreck <= 0) {                             /* arco-iris no teto */
        static const float rb[6][3] = {{0.95f, 0.1f, 0.1f}, {1, 0.55f, 0.05f}, {1, 0.92f, 0.1f},
                                       {0.15f, 0.8f, 0.25f}, {0.15f, 0.4f, 0.95f}, {0.55f, 0.2f, 0.8f}};
        float ry = c->model == M_FUSCA ? top + 0.75f : cabTop + 0.1f;
        float rw = (c->model == M_FUSCA ? Wd * 0.55f : Wd * 0.9f) / 6, rl = m->cabL * (c->model == M_FUSCA ? 0.6f : 0.9f);
        for (int i = 0; i < 6; i++) {
            glColor3f(rb[i][0], rb[i][1], rb[i][2]);
            cbox(-rw * 3 + rw * (i + 0.5f), ry, m->cabZ - 0.05f, rw, 0.02f, rl);
        }
    }
    if (c->model == M_ESPORTIVO) {                                 /* aerofolio */
        glColor3f(0.08f, 0.08f, 0.08f);
        cbox(0.7f, top + 0.15f, -hl + 0.25f, 0.1f, 0.3f, 0.15f); cbox(-0.7f, top + 0.15f, -hl + 0.25f, 0.1f, 0.3f, 0.15f);
        glColor3f(r, g, b); cbox(0, top + 0.33f, -hl + 0.25f, Wd, 0.08f, 0.5f);
    }
    if (c->model == M_SUV) {                                       /* bagageiro e para-choques */
        glColor3f(0.1f, 0.1f, 0.1f);
        cbox(0.6f, cabTop + 0.14f, m->cabZ, 0.08f, 0.08f, m->cabL * 0.8f);
        cbox(-0.6f, cabTop + 0.14f, m->cabZ, 0.08f, 0.08f, m->cabL * 0.8f);
        cbox(0, bot + 0.1f, hl + 0.05f, Wd * 0.9f, 0.25f, 0.2f);
        cbox(0, bot + 0.1f, -hl - 0.05f, Wd * 0.9f, 0.25f, 0.2f);
    }
    glColor3f(0.05f, 0.05f, 0.05f);
    float wr = (c->model == M_SUV || c->model == M_PICAPE) ? 0.95f : c->model == M_ESPORTIVO ? 0.7f : c->model == M_FUSCA ? 0.62f : 0.8f;
    float wx = c->model == M_FUSCA ? hw - 0.2f : hw - 0.05f;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) cbox(sx * wx, wr / 2, sz * L * 0.32f, 0.28f, wr, wr);
    int glow = dayL < 0.6f && c->wreck <= 0;   /* farois acesos a noite */
    if (glow) glDisable(GL_LIGHTING);
    if (c->model == M_FUSCA) {   /* farois redondos nos paralamas */
        float fz = L * 0.32f, fx = hw - 0.17f;
        glColor3f(1.0f * k, 1.0f * k, 0.8f * k);
        for (int sx = -1; sx <= 1; sx += 2) { cbox(sx * fx, bot + 0.62f, fz + 0.58f, 0.26f, 0.26f, 0.1f); cbox(sx * fx, bot + 0.62f, fz + 0.6f, 0.16f, 0.34f, 0.08f); }
        glColor3f(0.8f * k, 0.05f, 0.05f);
        for (int sx = -1; sx <= 1; sx += 2) cbox(sx * fx, bot + 0.62f, -fz - 0.58f, 0.2f, 0.3f, 0.1f);
    } else {
    float ly = bot + m->hgt * 0.65f;
    glColor3f(1.0f * k, 1.0f * k, 0.8f * k);
    cbox(0.65f, ly, hl, 0.4f, 0.2f, 0.06f); cbox(-0.65f, ly, hl, 0.4f, 0.2f, 0.06f);
    glColor3f(0.8f * k, 0.05f, 0.05f);
    cbox(0.7f, ly, -hl, 0.35f, 0.2f, 0.06f); cbox(-0.7f, ly, -hl, 0.35f, 0.2f, 0.06f);
    }
    if (glow) glEnable(GL_LIGHTING);
    if (c->type == CAR_POLICE && c->wreck <= 0) {
        int on = ((int)(gtime * 6)) & 1;
        int siren = P.wanted > 0;
        glDisable(GL_LIGHTING);
        glColor3f(siren && on ? 1 : 0.4f, 0.05f, 0.05f); cbox(0.4f, cabTop + 0.21f, m->cabZ, 0.6f, 0.24f, 0.4f);
        glColor3f(0.05f, 0.1f, siren && !on ? 1 : 0.4f); cbox(-0.4f, cabTop + 0.21f, m->cabZ, 0.6f, 0.24f, 0.4f);
        glEnable(GL_LIGHTING);
    }
    glPopMatrix();
}

/* ---------------------------------------------------------- fonte 5x7 */
static const unsigned char FONT[59][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},{0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0x00,0x08,0x07,0x03,0x00},
    {0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},{0x2A,0x1C,0x7F,0x1C,0x2A},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x80,0x70,0x30,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x00,0x60,0x60,0x00},{0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4D,0x33},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x31},{0x41,0x21,0x11,0x09,0x07},
    {0x36,0x49,0x49,0x49,0x36},{0x46,0x49,0x49,0x29,0x1E},{0x00,0x00,0x14,0x00,0x00},{0x00,0x40,0x34,0x00,0x00},
    {0x00,0x08,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},{0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x59,0x09,0x06},
    {0x3E,0x41,0x5D,0x59,0x4E},{0x7C,0x12,0x11,0x12,0x7C},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x41,0x3E},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x41,0x51,0x73},
    {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},{0x7F,0x02,0x1C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},
    {0x03,0x01,0x7F,0x01,0x03},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},{0x03,0x04,0x78,0x04,0x03},{0x61,0x59,0x49,0x4D,0x43},
};

static void textRaw(float x, float y, float s, const char *t) {
    glBegin(GL_QUADS);
    for (; *t; t++, x += 6 * s) {
        int c = *t;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 32 || c > 90) continue;
        const unsigned char *g = FONT[c - 32];
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if ((g[col] >> row) & 1) {
                    float px = x + col * s, py = y + row * s;
                    glVertex2f(px, py); glVertex2f(px + s, py); glVertex2f(px + s, py + s); glVertex2f(px, py + s);
                }
    }
    glEnd();
}
static float textW(const char *t, float s) { return strlen(t) * 6 * s - s; }
static void text(float x, float y, float s, const char *t, float r, float g, float b) {
    glColor4f(0, 0, 0, 0.85f); textRaw(x + s * 0.6f, y + s * 0.6f, s, t);
    glColor4f(r, g, b, 1); textRaw(x, y, s, t);
}
static void textC(float y, float s, const char *t, float r, float g, float b) {
    text((HW - textW(t, s)) / 2, y, s, t, r, g, b);
}

/* --------------------------------------------------------------- cidade */
static void addBuilding(float x0, float z0, float x1, float z1, float h, int kind) {
    if (nb >= MAXB) return;
    static const float pal[][3] = {
        {0.85f, 0.78f, 0.62f}, {0.62f, 0.62f, 0.66f}, {0.66f, 0.36f, 0.28f}, {0.5f, 0.62f, 0.75f},
        {0.9f, 0.9f, 0.88f}, {0.75f, 0.6f, 0.45f}, {0.45f, 0.5f, 0.45f}, {0.82f, 0.7f, 0.5f}};
    Building *b = &bl[nb++];
    b->x0 = x0; b->z0 = z0; b->x1 = x1; b->z1 = z1; b->h = h; b->kind = kind;
    int p = rand() % 8;
    b->r = pal[p][0]; b->g = pal[p][1]; b->b = pal[p][2];
}

static Building *addThing(float cx, float cz, float hw, float h, int kind, float r, float g, float b) {
    if (nb >= MAXB) return NULL;
    addBuilding(cx - hw, cz - hw, cx + hw, cz + hw, h, kind);
    Building *q = &bl[nb - 1];
    q->r = r; q->g = g; q->b = b;
    return q;
}
/* lugar livre: fora das estradas e longe de outras coisas */
static int freeSpot(float x, float z, float r) {
    if (onOutRoad(x, z, r)) return 0;
    for (int i = 0; i < nb; i++) {
        Building *b = &bl[i];
        if (x + r > b->x0 && x - r < b->x1 && z + r > b->z0 && z - r < b->z1) return 0;
    }
    return 1;
}

static void genOutskirts(void) {
    int t;
    /* --- praia --- */
    for (int k = 0; k < 3; k++) { /* quiosques */
        float z = 40 + k * 150 + frand(-10, 10);
        addThing(EDGE + 22, z, 3.2f, 3.2f, K_QUIOSQUE, 0.55f, 0.35f, 0.18f);
    }
    for (int n = 0, t = 0; n < 45 && t < 3000; t++) { /* palmeiras */
        float x = frand(EDGE + 6, SHORE - 20), z = frand(-ROAD / 2 + 4, DESERT_END - 8);
        if (!freeSpot(x, z, 3)) continue;
        addThing(x, z, 0.35f, 9, K_PALMEIRA, frand(0, 2 * PI), frand(0.6f, 1.2f), 0);
        n++;
    }
    static const float uc[][3] = {{0.9f, 0.15f, 0.15f}, {0.1f, 0.4f, 0.9f}, {0.95f, 0.8f, 0.1f}, {0.15f, 0.7f, 0.3f}, {0.95f, 0.45f, 0.1f}};
    int ns = 0;
    for (int n = 0, t = 0; n < 26 && t < 3000; t++) { /* guarda-sois + banhistas */
        float x = frand(SHORE - 32, SHORE - 10), z = frand(0, DESERT_END - 20);
        if (!freeSpot(x, z, 3.5f)) continue;
        int c = rand() % 5;
        addThing(x, z, 0.15f, 2.6f, K_GUARDASOL, uc[c][0], uc[c][1], uc[c][2]);
        if (ns < NSUN && rand() % 3 != 0) {
            static const float sw[][3] = {{0.9f, 0.1f, 0.2f}, {0.1f, 0.2f, 0.8f}, {0.1f, 0.6f, 0.3f}, {0.95f, 0.6f, 0.1f}};
            int q = rand() % 4;
            sun[ns].x = x + 1.6f; sun[ns].z = z; sun[ns].a = PI / 2 + frand(-0.3f, 0.3f);
            sun[ns].sr = sw[q][0]; sun[ns].sg = sw[q][1]; sun[ns].sb = sw[q][2];
            ns++;
        }
        n++;
    }
    for (; ns < NSUN; ns++) sun[ns].x = -9999;
    /* --- deserto --- */
    float gx = HWY_X + 26, gz = DESERT_END - 45; /* posto de gasolina */
    addBuilding(gx - 6, gz - 4, gx + 6, gz + 4, 4.5f, K_POSTO);
    bl[nb - 1].r = 0.95f; bl[nb - 1].g = 0.95f; bl[nb - 1].b = 0.92f;
    for (int k = -1; k <= 1; k += 2) addThing(gx + k * 3, gz - 14, 0.4f, 1.6f, K_BOMBA, 0.85f, 0.12f, 0.1f);
    for (int n = 0; n < 12; n++) /* mesas no horizonte (alem do limite) */
        addBuilding(-40 + n * 45 + frand(-8, 8), DESERT_END + 2 + frand(0, 10), -40 + n * 45 + frand(30, 50), DESERT_END + frand(25, 45), frand(18, 40), K_ROCHA),
        bl[nb - 1].r = 0.72f, bl[nb - 1].g = 0.42f, bl[nb - 1].b = 0.25f;
    for (int n = 0; n < 4; n++) /* mesas a oeste do deserto */
        addBuilding(-ROAD / 2 - 40, EDGE + 10 + n * 55, -ROAD / 2 - 2, EDGE + 50 + n * 55, frand(14, 30), K_ROCHA),
        bl[nb - 1].r = 0.7f, bl[nb - 1].g = 0.4f, bl[nb - 1].b = 0.24f;
    for (int n = 0, t = 0; n < 28 && t < 3000; t++) { /* pedras */
        float x = frand(0, EDGE - 5), z = frand(EDGE + 8, DESERT_END - 8), s = frand(1, 3.2f);
        if (!freeSpot(x, z, s + 3)) continue;
        float sh = frand(0.8f, 1.1f);
        addThing(x, z, s, frand(1, 3.5f), K_ROCHA, 0.62f * sh, 0.45f * sh, 0.32f * sh);
        n++;
    }
    for (int n = 0, t = 0; n < 70 && t < 4000; t++) { /* cactos */
        float x = frand(-4, EDGE - 3), z = frand(EDGE + 6, DESERT_END - 6);
        if (!freeSpot(x, z, 2.5f)) continue;
        addThing(x, z, 0.4f, frand(3, 6), K_CACTO, (float)(rand() % 3), frand(0.35f, 0.6f), frand(0, 1));
        n++;
    }
    (void)t;
}

static void genCity(void) {
    nb = 0;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float x0 = i * CELL + ROAD / 2 + 3, z0 = j * CELL + ROAD / 2 + 3;
            float x1 = (i + 1) * CELL - ROAD / 2 - 3, z1 = (j + 1) * CELL - ROAD / 2 - 3;
            int park = (rand() % 6 == 0) || (i == 0 && j == 0);
            isPark[i][j] = park;
            if (park) {
                for (int t = 0; t < 7; t++) {
                    float tx = frand(x0 + 2, x1 - 2), tz = frand(z0 + 2, z1 - 2);
                    addBuilding(tx - 0.35f, tz - 0.35f, tx + 0.35f, tz + 0.35f, 5, 1);
                }
                continue;
            }
            int t = rand() % 3;
            float mx = (x0 + x1) / 2, mz = (z0 + z1) / 2, gap = 1.5f;
            if (t == 0) addBuilding(x0, z0, x1, z1, frand(15, 55), 0);
            else if (t == 1) {
                addBuilding(x0, z0, mx - gap, z1, frand(8, 40), 0);
                addBuilding(mx + gap, z0, x1, z1, frand(8, 40), 0);
            } else {
                addBuilding(x0, z0, mx - gap, mz - gap, frand(6, 30), 0);
                addBuilding(mx + gap, z0, x1, mz - gap, frand(6, 30), 0);
                addBuilding(x0, mz + gap, mx - gap, z1, frand(6, 30), 0);
                addBuilding(mx + gap, mz + gap, x1, z1, frand(6, 30), 0);
            }
        }
    genOutskirts();
}

static void addLamp(float x, float z) { if (nLamp < MAXLAMP) { lampX[nLamp] = x; lampZ[nLamp] = z; nLamp++; } }

/* poste: base em (bx,bz), braco ate a lampada em (lx,lz) */
static void drawLampPost(float bx, float bz, float lx, float lz, float baseY) {
    glColor3f(0.25f, 0.25f, 0.28f);
    cbox(bx, baseY + 3.2f, bz, 0.22f, 6.4f, 0.22f);
    float dx = lx - bx, dz = lz - bz, len = sqrtf(dx * dx + dz * dz);
    glPushMatrix(); glTranslatef((bx + lx) / 2, baseY + 6.3f, (bz + lz) / 2); glRotatef(atan2f(dx, dz) * 57.29578f, 0, 1, 0);
    cbox(0, 0, 0, 0.15f, 0.15f, len + 0.15f);
    glPopMatrix();
    cbox(lx, baseY + 6.2f, lz, 0.6f, 0.25f, 0.6f);
}

/* janelas acesas: lista desenhada so a noite, sem luz */
static void buildNightList(void) {
    nightList = glGenLists(1);
    glNewList(nightList, GL_COMPILE);
    glBegin(GL_QUADS);
    for (int i = 0; i < nb; i++) {
        Building *q = &bl[i];
        if (q->kind != K_PREDIO) continue;
        for (float y = 3.0f; y < q->h - 2.0f; y += 3.6f)
            for (int f = 0; f < 4; f++) {
                float len = (f & 1) ? q->z1 - q->z0 : q->x1 - q->x0;
                int n = (int)(len / 2.4f);
                for (int w = 0; w < n; w++) {
                    if (rand() % 100 < 45) continue;
                    float t = rand() % 4 * 0.06f;
                    glColor3f(1.0f - t * 0.5f, 0.85f - t, 0.45f + t * 0.8f);
                    float a = (f & 1 ? q->z0 : q->x0) + (w + 0.2f) * len / n, b = a + len / n * 0.6f, y0 = y + 0.2f, y1 = y + 1.3f;
                    if (f == 0) { float z = q->z0 - 0.08f; glVertex3f(a, y0, z); glVertex3f(b, y0, z); glVertex3f(b, y1, z); glVertex3f(a, y1, z); }
                    if (f == 2) { float z = q->z1 + 0.08f; glVertex3f(a, y0, z); glVertex3f(b, y0, z); glVertex3f(b, y1, z); glVertex3f(a, y1, z); }
                    if (f == 1) { float x = q->x0 - 0.08f; glVertex3f(x, y0, a); glVertex3f(x, y0, b); glVertex3f(x, y1, b); glVertex3f(x, y1, a); }
                    if (f == 3) { float x = q->x1 + 0.08f; glVertex3f(x, y0, a); glVertex3f(x, y0, b); glVertex3f(x, y1, b); glVertex3f(x, y1, a); }
                }
            }
    }
    glEnd();
    glEndList();
}

static void buildCityList(void) {
    cityList = glGenLists(1);
    glNewList(cityList, GL_COMPILE);
    glColor3f(0.27f, 0.47f, 0.22f); quadT(-600, -600, EDGE, EDGE, -0.02f);              /* grama */
    glColor3f(0.93f, 0.85f, 0.6f);  quadT(EDGE, -600, SHORE - 7, EDGE + 600, -0.02f);   /* areia da praia */
    glColor3f(0.8f, 0.7f, 0.5f);    quadT(SHORE - 7, -600, SHORE, EDGE + 600, -0.02f);  /* areia molhada */
    glColor3f(0.86f, 0.68f, 0.42f); quadT(-600, EDGE, EDGE, EDGE + 600, -0.02f);        /* deserto */
    glColor3f(0.1f, 0.45f, 0.65f);  quadT(SHORE, -600, SHORE + 600, EDGE + 600, -0.3f); /* mar (as ondas perto do jogador sao desenhadas por cima) */
    glColor3f(0.06f, 0.33f, 0.55f);
    for (float x = SHORE + 25; x < SHORE + 600; x += 45) quadT(x, -600, x + 18, EDGE + 600, -0.29f); /* mar fundo */
    /* manchas e ondulacoes na areia do deserto */
    glColor3f(0.8f, 0.62f, 0.38f);
    for (int k = 0; k < 90; k++) {
        float x = frand(-ROAD / 2, EDGE - 10), z = frand(EDGE + 2, DESERT_END - 4), l = frand(6, 20);
        if (onOutRoad(x, z, l)) continue;
        quadY(x, z, x + l, z + frand(0.6f, 1.6f), -0.005f);
    }
    /* estradas de fora */
    glColor3f(0.22f, 0.22f, 0.24f);
    quadT(HWY_X - DRW / 2, EDGE, HWY_X + DRW / 2, DESERT_END - 15, 0);
    quadT(-ROAD / 2, DROAD_Z - DRW / 2, HWY_X - DRW / 2, DROAD_Z + DRW / 2, 0);
    quadY(HWY_X + DRW / 2, DROAD_Z - DRW / 2, EDGE + 4, DROAD_Z + DRW / 2, 0);
    quadY(EDGE + 4, DROAD_Z - 14, EDGE + 32, DROAD_Z + 14, 0);  /* estacionamento */
    quadY(HWY_X - 6, DESERT_END - 60, HWY_X + 40, DESERT_END - 15, 0.001f); /* patio do posto */
    glColor3f(0.85f, 0.75f, 0.2f);
    for (float z = EDGE + 3; z < DESERT_END - 18; z += 6) if (fabsf(z - DROAD_Z) > DRW / 2 + 1) quadY(HWY_X - 0.15f, z, HWY_X + 0.15f, z + 3, 0.02f);
    for (float x = -ROAD / 2 + 2; x < EDGE + 2; x += 6) if (fabsf(x - HWY_X) > DRW / 2 + 1) quadY(x, DROAD_Z - 0.15f, x + 3, DROAD_Z + 0.15f, 0.02f);
    glColor3f(0.95f, 0.95f, 0.95f);
    for (float x = EDGE + 7; x < EDGE + 31; x += 4) { quadY(x, DROAD_Z - 13, x + 0.2f, DROAD_Z - 8, 0.02f); quadY(x, DROAD_Z + 8, x + 0.2f, DROAD_Z + 13, 0.02f); }
    glColor3f(0.2f, 0.2f, 0.22f); quadY(-ROAD / 2, -ROAD / 2, WORLD + ROAD / 2, WORLD + ROAD / 2, 0); /* asfalto */
    /* faixas da rua */
    glColor3f(0.85f, 0.75f, 0.2f);
    for (int k = 0; k <= N; k++)
        for (int i = 0; i < N; i++)
            for (float s = i * CELL + ROAD / 2 + 1; s < (i + 1) * CELL - ROAD / 2 - 2; s += 5) {
                quadY(s, k * CELL - 0.15f, s + 2.5f, k * CELL + 0.15f, 0.02f);
                quadY(k * CELL - 0.15f, s, k * CELL + 0.15f, s + 2.5f, 0.02f);
            }
    /* faixas de pedestre */
    glColor3f(0.9f, 0.9f, 0.9f);
    for (int i = 0; i <= N; i++)
        for (int j = 0; j <= N; j++) {
            float cx = i * CELL, cz = j * CELL;
            for (float s = -ROAD / 2 + 1; s < ROAD / 2 - 1; s += 1.6f) {
                quadY(cx + s, cz + ROAD / 2 - 2.2f, cx + s + 0.8f, cz + ROAD / 2 - 0.4f, 0.02f);
                quadY(cx + s, cz - ROAD / 2 + 0.4f, cx + s + 0.8f, cz - ROAD / 2 + 2.2f, 0.02f);
                quadY(cx + ROAD / 2 - 2.2f, cz + s, cx + ROAD / 2 - 0.4f, cz + s + 0.8f, 0.02f);
                quadY(cx - ROAD / 2 + 0.4f, cz + s, cx - ROAD / 2 + 2.2f, cz + s + 0.8f, 0.02f);
            }
        }
    /* calcadas e parques */
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float x0 = i * CELL + ROAD / 2, z0 = j * CELL + ROAD / 2;
            float x1 = (i + 1) * CELL - ROAD / 2, z1 = (j + 1) * CELL - ROAD / 2;
            glColor3f(0.62f, 0.62f, 0.6f); box(x0, 0, z0, x1, 0.25f, z1);
            if (isPark[i][j]) { glColor3f(0.3f, 0.6f, 0.25f); box(x0 + 3, 0.25f, z0 + 3, x1 - 3, 0.3f, z1 - 3); }
        }
    /* postes de luz: duas esquinas de cada quarteirao */
    nLamp = 0;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float x0 = i * CELL + ROAD / 2 + 0.8f, z0 = j * CELL + ROAD / 2 + 0.8f;
            float x1 = (i + 1) * CELL - ROAD / 2 - 0.8f, z1 = (j + 1) * CELL - ROAD / 2 - 0.8f;
            drawLampPost(x0, z0, x0 - 1.8f, z0 - 1.8f, 0.25f); addLamp(x0 - 1.8f, z0 - 1.8f);
            drawLampPost(x1, z1, x1 + 1.8f, z1 + 1.8f, 0.25f); addLamp(x1 + 1.8f, z1 + 1.8f);
        }
    for (float z = EDGE + 30; z < DESERT_END - 20; z += 45) { /* rodovia do deserto */
        drawLampPost(HWY_X + DRW / 2 + 1.5f, z, HWY_X + DRW / 2 - 1.5f, z, 0); addLamp(HWY_X + DRW / 2 - 1.5f, z);
    }
    for (float x = 20; x < EDGE; x += 60) { /* estrada deserto -> praia */
        if (fabsf(x - HWY_X) < 20) continue;
        drawLampPost(x, DROAD_Z - DRW / 2 - 1.5f, x, DROAD_Z - DRW / 2 + 1.5f, 0); addLamp(x, DROAD_Z - DRW / 2 + 1.5f);
    }
    for (float z = DROAD_Z - 12; z <= DROAD_Z + 12; z += 24) { /* estacionamento da praia */
        drawLampPost(EDGE + 33, z, EDGE + 30, z, 0); addLamp(EDGE + 30, z);
    }
    /* muro da borda */
    glColor3f(0.7f, 0.68f, 0.64f);
    float a = -ROAD / 2 - 1, b = WORLD + ROAD / 2 + 1;
    (void)b;
    box(a, 0, a, SEA_LIM + 2, 1.2f, a + 1);          /* norte */
    box(a, 0, a, a + 1, 1.2f, DESERT_END);           /* oeste */
    /* canopia do posto */
    {
        float gx = HWY_X + 26, gz = DESERT_END - 45;
        glColor3f(0.85f, 0.85f, 0.85f);
        for (int k = -1; k <= 1; k += 2) cbox(gx + k * 5.5f, 2.9f, gz - 14, 0.4f, 5.8f, 0.4f);
        glColor3f(0.85f, 0.12f, 0.1f); box(gx - 8, 5.8f, gz - 19, gx + 8, 6.6f, gz - 9);
        glColor3f(0.95f, 0.95f, 0.95f); box(gx - 8.05f, 6.0f, gz - 19.05f, gx + 8.05f, 6.3f, gz - 8.95f);
    }
    /* predios e arvores */
    for (int i = 0; i < nb; i++) {
        Building *q = &bl[i];
        float cx = (q->x0 + q->x1) / 2, cz = (q->z0 + q->z1) / 2;
        if (q->kind == K_PALMEIRA) {               /* r = direcao da inclinacao, g = quanto inclina */
            float lx = sinf(q->r) * q->g, lz = cosf(q->r) * q->g, px = cx, pz = cz;
            glColor3f(0.55f, 0.4f, 0.25f);
            for (int s = 0; s < 7; s++) {
                float f = s / 7.0f;
                cbox(px, s * 1.2f + 0.6f, pz, 0.5f - f * 0.1f, 1.25f, 0.5f - f * 0.1f);
                px += lx * f * 0.45f; pz += lz * f * 0.45f;
            }
            float ty = 8.6f;
            glColor3f(0.35f, 0.25f, 0.12f); cbox(px, ty - 0.3f, pz, 0.8f, 0.6f, 0.8f); /* cocos */
            for (int f = 0; f < 7; f++) {
                glPushMatrix(); glTranslatef(px, ty, pz); glRotatef(f * 51.4f + q->r * 30, 0, 1, 0); glRotatef(-28, 1, 0, 0);
                glColor3f(0.15f, 0.5f + (f & 1) * 0.08f, 0.15f); box(-0.45f, -0.08f, 0, 0.45f, 0.08f, 3.6f);
                glPopMatrix();
            }
            continue;
        }
        if (q->kind == K_GUARDASOL) {
            glColor3f(0.9f, 0.9f, 0.9f); cbox(cx, 1.3f, cz, 0.1f, 2.6f, 0.1f);
            glBegin(GL_TRIANGLES);
            for (int s = 0; s < 8; s++) {
                float a0 = s * PI / 4, a1 = (s + 1) * PI / 4;
                if (s & 1) glColor3f(0.97f, 0.97f, 0.97f); else glColor3f(q->r, q->g, q->b);
                glNormal3f(0, 1, 0);
                glVertex3f(cx, 3.0f, cz); glVertex3f(cx + cosf(a0) * 2.2f, 2.3f, cz + sinf(a0) * 2.2f);
                glVertex3f(cx + cosf(a1) * 2.2f, 2.3f, cz + sinf(a1) * 2.2f);
            }
            glEnd();
            glColor3f(q->g, q->b, q->r); quadY(cx + 0.6f, cz - 0.6f, cx + 2.8f, cz + 0.6f, 0.01f); /* toalha */
            continue;
        }
        if (q->kind == K_CACTO) {                  /* r = quantos bracos, b = lado */
            float h = q->h, sd = q->b > 0.5f ? 1 : -1;
            glColor3f(0.2f, 0.5f, 0.22f); cbox(cx, h / 2, cz, 0.7f, h, 0.7f);
            glColor3f(0.25f, 0.58f, 0.27f); cbox(cx, h + 0.1f, cz, 0.5f, 0.2f, 0.5f);
            glColor3f(0.2f, 0.5f, 0.22f);
            for (int a = 0; a < (int)q->r; a++, sd = -sd) {
                float ay = h * (a ? 0.45f : q->g);
                cbox(cx + sd * 0.7f, ay, cz, 0.8f, 0.45f, 0.45f);
                cbox(cx + sd * 1.0f, ay + 0.8f, cz, 0.45f, 1.6f, 0.45f);
            }
            continue;
        }
        if (q->kind == K_ROCHA) {
            glColor3f(q->r, q->g, q->b); box(q->x0, 0, q->z0, q->x1, q->h, q->z1);
            float w = q->x1 - q->x0, d = q->z1 - q->z0;
            glColor3f(q->r * 0.85f, q->g * 0.85f, q->b * 0.85f);
            box(q->x0 + w * 0.15f, q->h, q->z0 + d * 0.2f, q->x1 - w * 0.25f, q->h + fminf(w, d) * 0.15f, q->z1 - d * 0.1f);
            if (q->h > 10) { glColor3f(q->r * 0.8f, q->g * 0.75f, q->b * 0.7f);
                box(q->x0 - 0.05f, q->h * 0.55f, q->z0 - 0.05f, q->x1 + 0.05f, q->h * 0.6f, q->z1 + 0.05f); }
            continue;
        }
        if (q->kind == K_QUIOSQUE) {
            glColor3f(q->r, q->g, q->b); box(q->x0, 0, q->z0, q->x1, 2.4f, q->z1);
            glColor3f(0.95f, 0.9f, 0.75f); box(q->x0 - 0.3f, 1.1f, q->z0 - 0.3f, q->x1 + 0.3f, 1.25f, q->z1 + 0.3f); /* balcao */
            glColor3f(0.85f, 0.75f, 0.35f); box(q->x0 - 1.2f, 2.4f, q->z0 - 1.2f, q->x1 + 1.2f, 3.0f, q->z1 + 1.2f); /* palha */
            box(q->x0 - 0.2f, 3.0f, q->z0 - 0.2f, q->x1 + 0.2f, 3.6f, q->z1 + 0.2f);
            continue;
        }
        if (q->kind == K_BOMBA) {
            glColor3f(q->r, q->g, q->b); box(q->x0, 0, q->z0, q->x1, q->h, q->z1);
            glColor3f(0.1f, 0.1f, 0.1f); box(q->x0 - 0.02f, 1.0f, q->z0 - 0.02f, q->x1 + 0.02f, 1.35f, q->z1 + 0.02f);
            continue;
        }
        if (q->kind == K_POSTO) {
            glColor3f(q->r, q->g, q->b); box(q->x0, 0, q->z0, q->x1, q->h, q->z1);
            glColor3f(0.85f, 0.12f, 0.1f); box(q->x0 - 0.1f, q->h - 1, q->z0 - 0.1f, q->x1 + 0.1f, q->h, q->z1 + 0.1f);
            glColor3f(0.3f, 0.45f, 0.6f); box(q->x0 + 1, 0.5f, q->z0 - 0.06f, q->x1 - 4, 2.6f, q->z0);
            glColor3f(0.2f, 0.2f, 0.2f); box(q->x1 - 3.2f, 0, q->z0 - 0.06f, q->x1 - 1.4f, 2.4f, q->z0);
            continue;
        }
        if (q->kind == 1) {
            glColor3f(0.4f, 0.26f, 0.14f); cbox(cx, 1.5f, cz, 0.6f, 3.0f, 0.6f);
            glColor3f(0.18f, 0.48f, 0.18f); cbox(cx, 3.8f, cz, 3.2f, 2.4f, 3.2f);
            glColor3f(0.22f, 0.55f, 0.2f); cbox(cx, 5.3f, cz, 2.0f, 1.2f, 2.0f);
            continue;
        }
        glColor3f(q->r, q->g, q->b); box(q->x0, 0.25f, q->z0, q->x1, q->h, q->z1);
        glColor3f(0.18f, 0.24f, 0.33f);                                    /* janelas */
        for (float y = 3.0f; y < q->h - 2.0f; y += 3.6f) box(q->x0 - 0.05f, y, q->z0 - 0.05f, q->x1 + 0.05f, y + 1.5f, q->z1 + 0.05f);
        glColor3f(q->r * 0.6f, q->g * 0.6f, q->b * 0.6f);                 /* beiral */
        box(q->x0 - 0.3f, q->h, q->z0 - 0.3f, q->x1 + 0.3f, q->h + 0.6f, q->z1 + 0.3f);
        glColor3f(0.2f, 0.2f, 0.2f);                                       /* porta */
        cbox((q->x0 + q->x1) / 2, 1.4f, q->z0 - 0.06f, 1.8f, 2.4f, 0.1f);
        if (i % 3 == 0) {
            glColor3f(0.55f, 0.55f, 0.55f);
            cbox(q->x0 + 3, q->h + 1.5f, q->z0 + 3, 3, 2, 3);
        }
    }
    glEndList();
}

/* --------------------------------------------------------------- spawns */
static void sidewalkPoint(int bi, int bj, int k, float *x, float *z) {
    float x0 = bi * CELL + ROAD / 2 + 1.5f, x1 = (bi + 1) * CELL - ROAD / 2 - 1.5f;
    float z0 = bj * CELL + ROAD / 2 + 1.5f, z1 = (bj + 1) * CELL - ROAD / 2 - 1.5f;
    switch (k & 3) {
    case 0: *x = x0; *z = z0; break;
    case 1: *x = x1; *z = z0; break;
    case 2: *x = x1; *z = z1; break;
    default: *x = x0; *z = z1;
    }
}
static void randomSidewalk(float *x, float *z) {
    int bi = rand() % N, bj = rand() % N, k = rand() % 4;
    float ax, az, bx, bz, t = frand(0.15f, 0.85f);
    sidewalkPoint(bi, bj, k, &ax, &az); sidewalkPoint(bi, bj, k + 1, &bx, &bz);
    *x = ax + (bx - ax) * t; *z = az + (bz - az) * t;
}

static void spawnPed(Ped *p) {
    memset(p, 0, sizeof *p);
    p->active = p->alive = 1;
    p->bi = rand() % N; p->bj = rand() % N; p->cw = rand() % 2;
    int c = rand() % 4, nxt = p->cw ? (c + 1) % 4 : (c + 3) % 4;
    float ax, az, bx, bz, t = frand(0, 1);
    sidewalkPoint(p->bi, p->bj, c, &ax, &az); sidewalkPoint(p->bi, p->bj, nxt, &bx, &bz);
    p->x = ax + (bx - ax) * t; p->z = az + (bz - az) * t; p->corner = nxt;
    p->sr = frand(0.1f, 1); p->sg = frand(0.1f, 1); p->sb = frand(0.1f, 1);
    float d = frand(0.1f, 0.5f); p->pr = d; p->pg = d; p->pb = d + frand(0, 0.3f);
    p->anim = frand(0, 6);
}

static Car *freeCar(void) {
    for (int i = 0; i < MAXCARS; i++) if (!cars[i].active) return &cars[i];
    return NULL;
}

static void placeOnNode(Car *c, int i, int j, int d) {
    c->dir = d; c->nx = i + DX[d]; c->nz = j + DZ[d];
    c->x = i * CELL - DZ[d] * LANE; c->z = j * CELL + DX[d] * LANE;
    c->a = atan2f((float)DX[d], (float)DZ[d]);
}

static void spawnTraffic(Car *c, float minDist) {
    static const int mix[] = {M_SEDAN, M_SEDAN, M_FUSCA, M_SUV, M_SUV, M_PICAPE, M_MUSCLE, M_ESPORTIVO, M_FUSCA, M_SEDAN};
    int i, j, d, tries = 0;
    do { i = rand() % (N + 1); j = rand() % (N + 1); } while (++tries < 60 && dist2(i * CELL, j * CELL, P.x, P.z) < minDist);
    do d = rand() % 4; while (!validDir(i, j, d));
    memset(c, 0, sizeof *c);
    c->active = 1; c->type = CAR_CIVIL; c->ai = AI_TRAFFIC;
    c->model = mix[rand() % 10]; c->hp = c->maxHp = MODELS[c->model].hp;
    placeOnNode(c, i, j, d);
    int p = rand() % NCOLORS; c->r = CARCOL[p][0]; c->g = CARCOL[p][1]; c->b = CARCOL[p][2];
    c->speed = 8;
}

static void spawnPolice(void) {
    Car *c = freeCar();
    if (!c) return;
    int i, j, d, tries = 0;
    float dd;
    do { i = rand() % (N + 1); j = rand() % (N + 1); dd = dist2(i * CELL, j * CELL, P.x, P.z); }
    while (++tries < 80 && (dd < 110 || dd > 260));
    do d = rand() % 4; while (!validDir(i, j, d));
    memset(c, 0, sizeof *c);
    c->active = 1; c->type = CAR_POLICE; c->ai = AI_POLICE; c->hp = c->maxHp = 150; c->model = M_SEDAN;
    c->r = 0.95f; c->g = 0.95f; c->b = 0.97f; c->shootT = 2;
    placeOnNode(c, i, j, d);
}

static void newMission(void) {
    mState = 0;
    do randomSidewalk(&mX, &mZ); while (dist2(mX, mZ, P.x, P.z) < 60);
}

/* coloca o carro escolhido na garagem perto do ponto inicial */
static void spawnMyCar(void) {
    float sx = ROAD / 2 - 2.5f, sz = ROAD / 2 + 10;
    if (myCar >= 0) {
        Car *o = &cars[myCar];
        if (o->active && o->wreck <= 0 && o->ai != AI_TRAFFIC && o->type == CAR_CIVIL && o->model == gModel &&
            dist2(o->x, o->z, sx, sz) < 25) return; /* ainda esta ali */
    }
    for (int i = 0; i < MAXCARS; i++) /* libera a vaga */
        if (cars[i].active && i != P.inCar && dist2(cars[i].x, cars[i].z, sx, sz) < 6) cars[i].active = 0;
    Car *c = freeCar();
    if (!c) return;
    memset(c, 0, sizeof *c);
    c->active = 1; c->type = CAR_CIVIL; c->ai = AI_NONE; c->model = gModel;
    c->hp = c->maxHp = MODELS[gModel].hp;
    c->x = sx; c->z = sz; c->a = 0;
    if (gColor == RAINBOW) { c->rainbow = 1; c->r = 1; c->g = 0.3f; c->b = 0.6f; }
    else { c->r = CARCOL[gColor][0]; c->g = CARCOL[gColor][1]; c->b = CARCOL[gColor][2]; }
    myCar = (int)(c - cars);
}

static void respawnPlayer(void) {
    P.x = ROAD / 2 + 2; P.z = ROAD / 2 + 2; P.a = PI / 4; P.hp = 100; P.dead = 0; P.stam = 100; P.swim = 0;
    P.wanted = 0; P.crime = 0; P.inCar = -1; P.bustT = 0; P.wantedT = 0;
    for (int i = 0; i < MAXCARS; i++) if (cars[i].active && cars[i].type == CAR_POLICE) cars[i].active = 0;
    camA = P.a;
    B.x = P.x - 1.5f; B.z = P.z - 1.5f; B.inCar = 0; B.a = P.a; B.amp = 0;
    B.hp = 100; B.dead = 0; B.swim = 0;
    if (!inGarage) spawnMyCar();
}

static void sharkPlace(Shark *s, int nearPlayer);
/* jetskis estacionados na beira da agua */
static const float JETZ[NJET] = {DROAD_Z - 7, DROAD_Z + 7, 60, 300};
static int jetIdx[NJET] = {-1, -1, -1, -1};
static void spawnJetskis(void) {
    static const float col[NJET][3] = {{0.95f, 0.75f, 0.05f}, {0.1f, 0.75f, 0.3f}, {0.9f, 0.15f, 0.15f}, {0.2f, 0.45f, 0.95f}};
    for (int j = 0; j < NJET; j++) {
        if (jetIdx[j] >= 0) {
            Car *o = &cars[jetIdx[j]];
            if (o->active && o->model == M_JETSKI && o->wreck <= 0) continue;   /* ainda existe */
        }
        float jx = SHORE + 2.5f, jz = JETZ[j];
        if (dist2(jx, jz, P.x, P.z) < 60 && jetIdx[j] >= 0) continue;          /* nao aparece na cara do jogador */
        Car *c = freeCar();
        if (!c) return;
        memset(c, 0, sizeof *c);
        c->active = 1; c->type = CAR_CIVIL; c->ai = AI_NONE; c->model = M_JETSKI;
        c->hp = c->maxHp = MODELS[M_JETSKI].hp;
        c->x = jx; c->z = jz; c->a = PI / 2;
        c->r = col[j][0]; c->g = col[j][1]; c->b = col[j][2];
        jetIdx[j] = (int)(c - cars);
    }
}

static void initGame(void) {
    memset(&P, 0, sizeof P);
    P.money = 250;
    respawnPlayer();
    for (int i = 0; i < NTRAFFIC; i++) spawnTraffic(&cars[i], 30);
    for (int i = 0; i < 45; i++) spawnPed(&peds[i]);
    for (int i = 0; i < MAXPICK; i++) {
        picks[i].active = 1; picks[i].kind = i < 9 ? 0 : 1;
        randomSidewalk(&picks[i].x, &picks[i].z);
    }
    newMission();
    for (int i = 0; i < NSHARK; i++) sharkPlace(&sharks[i], 0);
    spawnJetskis();
}

/* sai da garagem ja dentro do carro escolhido */
static void leaveGarage(void) {
    inGarage = 0;
    spawnMyCar();
    if (myCar >= 0) {
        Car *c = &cars[myCar];
        c->ai = AI_PLAYER; P.inCar = myCar; B.inCar = 1;
        P.x = c->x; P.z = c->z; P.a = c->a; camA = c->a;
        char b[64]; snprintf(b, sizeof b, "%s NA RUA!", MODELS[gModel].name); say(b);
    }
    hintT = 14;
}

/* --------------------------------------------------------------- efeitos */
static void particle(float x, float y, float z, float spd, float up, float r, float g, float b, float life, float size) {
    for (int i = 0; i < MAXPART; i++)
        if (!parts[i].active) {
            Part *p = &parts[i];
            p->active = 1; p->x = x; p->y = y; p->z = z;
            p->vx = frand(-spd, spd); p->vz = frand(-spd, spd); p->vy = frand(up * 0.3f, up);
            p->r = r; p->g = g; p->b = b; p->life = life * frand(0.6f, 1.0f); p->size = size;
            return;
        }
}

static void addCrime(int pts) {
    P.crime += pts;
    int w = P.crime / 3 + 1;
    if (w > 5) w = 5;
    if (w > P.wanted) P.wanted = w;
    P.wantedT = 0;
}

static void killPed(Ped *p, int byPlayer) {
    if (!p->alive) return;
    p->alive = 0; p->deadT = 10;
    for (int i = 0; i < 14; i++) particle(p->x, 1.0f, p->z, 3, 4, 0.7f, 0.0f, 0.0f, 0.8f, 0.18f);
    if (byPlayer) addCrime(1);
    for (int i = 0; i < MAXPEDS; i++)
        if (peds[i].active && peds[i].alive && dist2(peds[i].x, peds[i].z, p->x, p->z) < 25) peds[i].fleeT = 6;
}

static void hurtPlayer(float d) {
    if (P.dead) return;
    P.hp -= d; P.hurtT = 0.3f;
}

/* ------------------------------------------------------------- tubaroes */
static void sharkPlace(Shark *s, int nearPlayer) {
    memset(s, 0, sizeof *s);
    s->hp = 60; s->a = frand(-PI, PI); s->t = frand(0, 10);
    float zc = nearPlayer ? P.z : frand(0, DESERT_END);
    s->x = frand(SHORE + 40, SWIM_LIM - 10); s->z = clampf(zc + frand(-120, 120), -ROAD / 2, DESERT_END);
    s->tx = s->x; s->tz = s->z;
}

static void updateBuddy(float dt) {
    if (B.hurtT > 0) B.hurtT -= dt;
    if (B.dead) {                                   /* o tubarao levou: volta depois */
        B.deadT -= dt;
        if (B.deadT <= 0 && !P.swim && !P.dead) {
            B.dead = 0; B.hp = 100; B.swim = 0; B.amp = 0;
            if (P.inCar >= 0) B.inCar = 1;
            else {
                B.inCar = 0; B.x = P.x - cosf(P.a) * 1.9f; B.z = P.z + sinf(P.a) * 1.9f; pushOut(&B.x, &B.z, 0.45f);
                for (int q = 0; q < 20; q++) particle(B.x, 1, B.z, 2, 3, 0.95f, 0.95f, 0.95f, 0.5f, 0.22f);
            }
            say("SEU PARCEIRO VOLTOU!");
        }
        return;
    }
    if (!B.swim) B.hp = fminf(100, B.hp + 4 * dt);  /* se recupera em terra */
    if (P.inCar >= 0) { B.inCar = 1; B.x = P.x; B.z = P.z; return; }
    if (B.inCar) { B.inCar = 0; B.x = P.x + 1.5f; B.z = P.z; }
    if (B.waveT > 0) B.waveT -= dt;
    /* alvo: ao lado do jogador, quase na mesma linha (fora da frente da camera) */
    float tx = P.x - sinf(P.a) * 0.4f - cosf(P.a) * 1.9f, tz = P.z - cosf(P.a) * 0.4f + sinf(P.a) * 1.9f;
    int waiting = P.dead;
    if (P.dead) { tx = B.x; tz = B.z; }
    int wasSwim = B.swim;
    B.swim = B.x > SWIM_AT;
    if (B.swim && !wasSwim) for (int q = 0; q < 15; q++) particle(B.x, 0.2f, B.z, 3, 5, 0.8f, 0.92f, 1, 0.7f, 0.2f);
    float dx = tx - B.x, dz = tz - B.z, d = sqrtf(dx * dx + dz * dz);
    if (d > 45 && !waiting) {                       /* ficou muito pra tras: alcanca */
        B.x = tx; B.z = tz; pushOut(&B.x, &B.z, 0.45f); d = 0;
        for (int q = 0; q < 10; q++) particle(B.x, 1, B.z, 2, 3, 0.95f, 0.95f, 0.95f, 0.4f, 0.2f);
    }
    if (d > 0.7f) {
        float spd = fminf(d * 2.5f, 12.5f);
        if (B.swim) {                               /* nada um pouco mais rapido que o jogador pra acompanhar */
            spd = fminf(spd, 7.5f);
            if (frand(0, 1) < dt * 8) particle(B.x + sinf(B.a) * 0.8f, 0.1f, B.z + cosf(B.a) * 0.8f, 1.5f, 3, 0.85f, 0.95f, 1, 0.5f, 0.16f);
        } else if (B.x > SHORE) spd *= 0.6f;
        B.x += dx / d * spd * dt; B.z += dz / d * spd * dt;
        B.a += clampf(wrapA(atan2f(dx, dz) - B.a), -10 * dt, 10 * dt);
        B.anim += spd * dt * 1.6f;
        B.amp += (fminf(1, spd / 5) - B.amp) * fminf(1, 8 * dt);
        B.idleT = 0;
    } else {
        B.amp *= fmaxf(0, 1 - 8 * dt);
        float face = waiting ? atan2f(P.x - B.x, P.z - B.z) : P.a;
        B.a += clampf(wrapA(face - B.a), -4 * dt, 4 * dt);
        B.idleT += dt;
        if (B.swim) B.anim += dt * 1.5f;                   /* boiando */
        if (B.idleT > 7 && !B.swim) { B.idleT = 0; B.waveT = 1.8f; }   /* acena quando fica parado */
    }
    B.a = wrapA(B.a);
    /* nao fica em cima do jogador */
    float px = B.x - P.x, pz = B.z - P.z, pd = sqrtf(px * px + pz * pz);
    if (pd < 1.0f && pd > 0.001f) { B.x = P.x + px / pd; B.z = P.z + pz / pd; }
    pushOut(&B.x, &B.z, 0.45f);
    /* preso atras de um predio: teleporta */
    B.stuckT += dt;
    if (B.stuckT > 2) {
        if (d > 8 && dist2(B.x, B.z, B.lastX, B.lastZ) < 1.5f && !waiting && !B.swim) { B.x = tx; B.z = tz; pushOut(&B.x, &B.z, 0.45f); }
        B.stuckT = 0; B.lastX = B.x; B.lastZ = B.z;
    }
}

static void updateSharks(float dt) {
    int swimming = P.inCar < 0 && P.swim && !P.dead && P.x > SHARK_MINX - 4;
    int bSwim = !B.inCar && !B.dead && B.swim && B.x > SHARK_MINX - 4;
    for (int i = 0; i < NSHARK; i++) {
        Shark *s = &sharks[i];
        s->t += dt;
        if (s->lunge > 0) s->lunge -= dt;
        if (s->cd > 0) s->cd -= dt;
        if (s->state == 3) { /* morto: boia e afunda */
            s->deadT -= dt;
            if (s->deadT <= 0) sharkPlace(s, 0);
            continue;
        }
        float pd = dist2(s->x, s->z, P.x, P.z);
        /* fica perto da regiao do jogador para a praia nao ficar vazia */
        if (fabsf(s->z - P.z) > 260 && pd > 200) { sharkPlace(s, 1); continue; }
        /* presa: quem estiver nadando mais perto (jogador ou parceiro) */
        float bd = dist2(s->x, s->z, B.x, B.z);
        int prey = -1; float qd = 1e9f, qx = 0, qz = 0;
        if (swimming) { prey = 0; qd = pd; qx = P.x; qz = P.z; }
        if (bSwim && bd < qd) { prey = 1; qd = bd; qx = B.x; qz = B.z; }

        float want = 3.0f;
        if (s->state == 0) {                   /* patrulha */
            if (dist2(s->x, s->z, s->tx, s->tz) < 4) {
                s->tx = frand(SHORE + 25, SWIM_LIM - 10);
                s->tz = clampf(s->z + frand(-60, 60), -ROAD / 2, DESERT_END);
            }
            if (prey >= 0 && qd < 45) {
                s->state = 1;
                if (qd > 15) say(prey ? "CUIDADO! O TUBARAO VAI PEGAR SEU PARCEIRO!" : "CUIDADO! TUBARAO!");
            }
        } else if (s->state == 1) {            /* caca */
            s->tx = qx; s->tz = qz; want = 6.8f;
            if (prey < 0 || qd > 70) s->state = 0;
            else if (qd < 1.9f && s->cd <= 0) {    /* mordida */
                s->lunge = 0.6f; s->cd = 2.0f; s->state = 2;
                for (int q = 0; q < 30; q++) particle(qx, 0.3f, qz, 3, 5, 0.75f, 0.02f, 0.02f, 0.9f, 0.22f);
                if (prey == 0) { hurtPlayer(25); say("UM TUBARAO TE MORDEU!"); }
                else {
                    B.hp -= 34; B.hurtT = 0.4f;
                    if (B.hp <= 0) {
                        B.dead = 1; B.deadT = 15; B.hp = 0; B.amp = 0;
                        for (int q = 0; q < 40; q++) particle(B.x, 0.3f, B.z, 4, 6, 0.75f, 0.02f, 0.02f, 1.2f, 0.25f);
                        say("O TUBARAO PEGOU SEU PARCEIRO!");
                    } else say("UM TUBARAO MORDEU SEU PARCEIRO!");
                }
                s->tx = s->x + sinf(s->a) * 25; s->tz = s->z + cosf(s->a) * 25; /* passa direto e volta */
            }
        } else if (s->state == 2) {            /* recua um pouco antes de atacar de novo */
            want = 5;
            if (dist2(s->x, s->z, s->tx, s->tz) < 4 || s->cd <= 0.2f) s->state = prey >= 0 ? 1 : 0;
        }
        float ta = atan2f(s->tx - s->x, s->tz - s->z);
        s->a = wrapA(s->a + clampf(wrapA(ta - s->a), -1.8f * dt, 1.8f * dt));
        s->speed += (want - s->speed) * fminf(1, 1.5f * dt);
        s->x += sinf(s->a) * s->speed * dt; s->z += cosf(s->a) * s->speed * dt;
        if (s->x < SHARK_MINX) { s->x = SHARK_MINX; s->tx = s->x + 20; }
        if (s->x > SWIM_LIM) { s->x = SWIM_LIM; s->tx = s->x - 20; }
        s->z = clampf(s->z, -ROAD / 2 - 30, DESERT_END + 30);
        if (s->speed > 4 && frand(0, 1) < dt * 6)   /* rastro da barbatana */
            particle(s->x + sinf(s->a) * 0.6f, 0.15f, s->z + cosf(s->a) * 0.6f, 0.8f, 1, 0.9f, 0.97f, 1, 0.4f, 0.15f);
    }
}

static int shootShark(float x, float z) {
    for (int i = 0; i < NSHARK; i++) {
        Shark *s = &sharks[i];
        if (s->state == 3 || dist2(s->x, s->z, x, z) > 1.6f) continue;
        s->hp -= 12; s->state = 2; s->cd = 2.5f;
        s->tx = s->x + (s->x - P.x) * 3; s->tz = s->z + (s->z - P.z) * 3;   /* foge do atirador */
        for (int q = 0; q < 8; q++) particle(x, 0.3f, z, 2, 3, 0.75f, 0.02f, 0.02f, 0.6f, 0.18f);
        if (s->hp <= 0) { s->state = 3; s->deadT = 8; s->speed = 0; say("TUBARAO ABATIDO!"); }
        return 1;
    }
    return 0;
}

static void drawShark(Shark *s) {
    float rise = 0;                              /* salto da mordida */
    if (s->lunge > 0) rise = sinf((1 - s->lunge / 0.6f) * PI) * 1.4f;
    glPushMatrix();
    glTranslatef(s->x, waveH(s->x, s->z), s->z);
    glRotatef(s->a * 57.29578f, 0, 1, 0);
    if (s->state == 3) {                         /* barriga pra cima, afundando */
        float sink = fmaxf(0, 1.2f - s->deadT * 0.2f);
        glTranslatef(0, -0.25f - sink, 0); glRotatef(180, 0, 0, 1);
        glColor3f(0.92f, 0.92f, 0.9f); cbox(0, 0.4f, 0, 1.1f, 0.6f, 4.0f);
        glPopMatrix();
        return;
    }
    float wig = sinf(s->t * (s->speed > 5 ? 9 : 4)) * 12;
    if (rise > 0) {                              /* corpo inteiro para fora d'agua */
        glTranslatef(0, -0.9f + rise, 0); glRotatef(-25 * (rise / 1.4f), 1, 0, 0);
        glColor3f(0.42f, 0.47f, 0.53f); cbox(0, 0.5f, 0, 1.2f, 1.0f, 3.6f);         /* corpo */
        glColor3f(0.93f, 0.93f, 0.9f); cbox(0, 0.1f, 0.2f, 1.1f, 0.25f, 3.2f);       /* barriga */
        glColor3f(0.42f, 0.47f, 0.53f); cbox(0, 0.75f, 2.2f, 1.0f, 0.5f, 0.9f);       /* focinho */
        glColor3f(0.55f, 0.05f, 0.05f); cbox(0, 0.32f, 2.1f, 0.9f, 0.3f, 0.8f);       /* boca aberta */
        glColor3f(1, 1, 1);
        for (int k = -2; k <= 2; k++) { cbox(k * 0.18f, 0.48f, 2.45f, 0.08f, 0.12f, 0.08f); cbox(k * 0.18f, 0.18f, 2.4f, 0.08f, 0.12f, 0.08f); }
        glColor3f(0.42f, 0.47f, 0.53f); cbox(0, 0.05f, 2.0f, 0.9f, 0.15f, 0.8f);      /* mandibula */
        glColor3f(0.05f, 0.05f, 0.05f); cbox(0.55f, 0.8f, 1.6f, 0.06f, 0.15f, 0.15f); cbox(-0.55f, 0.8f, 1.6f, 0.06f, 0.15f, 0.15f);
        glColor3f(0.38f, 0.43f, 0.49f);
        cbox(0.8f, 0.3f, 0.6f, 0.7f, 0.08f, 0.6f); cbox(-0.8f, 0.3f, 0.6f, 0.7f, 0.08f, 0.6f); /* nadadeiras */
    } else {
        glTranslatef(0, 0, 0);
    }
    /* barbatana dorsal (sempre aparece) */
    glColor3f(0.38f, 0.43f, 0.49f);
    float fy = rise > 0 ? 1.0f : 0;
    for (int k = 0; k < 5; k++) cbox(0, fy + 0.12f + k * 0.2f, -0.1f * k, 0.14f, 0.22f, 0.9f - k * 0.15f);
    /* cauda balancando */
    glPushMatrix(); glTranslatef(0, rise > 0 ? 0.5f : -0.1f, -2.0f); glRotatef(wig, 0, 1, 0);
    cbox(0, 0.15f, -0.4f, 0.12f, 0.25f, 0.8f);
    cbox(0, 0.45f, -0.75f, 0.1f, 0.6f, 0.3f);
    glPopMatrix();
    glPopMatrix();
}

static void explodeCar(Car *c, int byPlayer) {
    if (c->wreck > 0) return;
    c->wreck = 15; c->speed = 0; c->hp = 0;
    for (int i = 0; i < 60; i++) {
        float t = frand(0, 1);
        particle(c->x, 1.2f, c->z, 9, 12, 1, 0.3f + t * 0.6f, 0.05f, 1.2f, 0.5f);
    }
    for (int i = 0; i < 25; i++) particle(c->x, 2, c->z, 3, 6, 0.25f, 0.25f, 0.25f, 2.0f, 0.9f);
    for (int i = 0; i < MAXPEDS; i++)
        if (peds[i].active && peds[i].alive && dist2(peds[i].x, peds[i].z, c->x, c->z) < 7) killPed(&peds[i], byPlayer);
    if (P.inCar >= 0 && &cars[P.inCar] == c) hurtPlayer(200);
    else if (P.inCar < 0 && dist2(P.x, P.z, c->x, c->z) < 7) hurtPlayer(60);
    if (byPlayer && c->type == CAR_POLICE) addCrime(3);
    for (int i = 0; i < MAXCARS; i++)
        if (cars[i].active && &cars[i] != c && cars[i].wreck <= 0 && dist2(cars[i].x, cars[i].z, c->x, c->z) < 6)
            cars[i].hp -= 40;
}

static void fireBullet(float x, float y, float z, float a, float spd, int fromPlayer) {
    for (int i = 0; i < MAXBUL; i++)
        if (!buls[i].active) {
            Bullet *b = &buls[i];
            b->active = 1; b->fromPlayer = fromPlayer; b->x = x; b->y = y; b->z = z;
            b->vx = sinf(a) * spd; b->vz = cosf(a) * spd; b->life = 0.8f;
            return;
        }
}

/* ---------------------------------------------------------------- carros */
static void chooseDir(Car *c) {
    int i = c->nx, j = c->nz, opts[4], no = 0;
    for (int d = 0; d < 4; d++) if (validDir(i, j, d) && d != (c->dir + 2) % 4) opts[no++] = d;
    if (no == 0) opts[no++] = (c->dir + 2) % 4;
    int best = opts[rand() % no];
    if (c->ai == AI_POLICE && P.wanted > 0) {
        float bd = 1e9f;
        for (int k = 0; k < no; k++) {
            float d = dist2((i + DX[opts[k]]) * CELL, (j + DZ[opts[k]]) * CELL, P.x, P.z);
            if (d < bd) { bd = d; best = opts[k]; }
        }
    }
    c->dir = best; c->nx = i + DX[best]; c->nz = j + DZ[best];
}

static void roadStep(Car *c, float want, float dt) {
    c->speed += (want - c->speed) * fminf(1, 2.5f * dt);
    float tx = c->nx * CELL - DZ[c->dir] * LANE, tz = c->nz * CELL + DX[c->dir] * LANE;
    float dx = tx - c->x, dz = tz - c->z, d = sqrtf(dx * dx + dz * dz);
    if (d < 1.2f) { chooseDir(c); return; }
    float step = fminf(c->speed * dt, d);
    c->x += dx / d * step; c->z += dz / d * step;
    c->a += wrapA(atan2f(dx, dz) - c->a) * fminf(1, 7 * dt);
}

/* volta para a malha de ruas apos perseguir em linha reta */
static void snapToRoad(Car *c) {
    int i = (int)clampf(roundf(c->x / CELL), 0, N), j = (int)clampf(roundf(c->z / CELL), 0, N);
    float vx = i * CELL - c->x, vz = j * CELL - c->z;
    int d = fabsf(vx) > fabsf(vz) ? (vx > 0 ? 0 : 2) : (vz > 0 ? 1 : 3);
    c->dir = d; c->nx = i; c->nz = j;
}

static int blockedAhead(Car *c) {
    float fx = sinf(c->a), fz = cosf(c->a);
    for (int i = -1; i < MAXCARS; i++) {
        float ox, oz;
        if (i < 0) {
            if (P.inCar >= 0 || P.dead) continue;
            ox = P.x; oz = P.z;
        } else {
            Car *o = &cars[i];
            if (!o->active || o == c || c->ignoreT > 0) continue;
            ox = o->x; oz = o->z;
        }
        float rx = ox - c->x, rz = oz - c->z;
        float f = rx * fx + rz * fz, l = fabsf(rx * fz - rz * fx);
        if (f > 0 && f < 9 && l < 2.4f) return 1;
    }
    return 0;
}

static void updateCars(float dt) {
    int nTraffic = 0, nPolice = 0;
    for (int i = 0; i < MAXCARS; i++) {
        Car *c = &cars[i];
        if (!c->active) continue;
        float pd = dist2(c->x, c->z, P.x, P.z);
        if (c->wreck > 0) {
            c->wreck -= dt;
            if (frand(0, 1) < dt * 8) particle(c->x, 2, c->z, 0.6f, 3, 0.2f, 0.2f, 0.2f, 1.6f, 0.7f);
            if (c->wreck <= 0 && P.inCar != i) c->active = 0;
            continue;
        }
        if (c->hp <= 0) { explodeCar(c, 1); continue; }
        if (c->hp < 35 && frand(0, 1) < dt * 6) particle(c->x + sinf(c->a) * 1.8f, 1.2f, c->z + cosf(c->a) * 1.8f, 0.4f, 2, 0.3f, 0.3f, 0.3f, 1.0f, 0.4f);

        if (c->ai == AI_TRAFFIC) {
            nTraffic++;
            if (c->ignoreT > 0) c->ignoreT -= dt;
            int bl_ = blockedAhead(c);
            if (bl_) { c->blockedT += dt; if (c->blockedT > 4) { c->ignoreT = 1.5f; c->blockedT = 0; } }
            else c->blockedT = 0;
            roadStep(c, bl_ ? 0 : 11, dt);
            if (pd > 330) spawnTraffic(c, 150);
        } else if (c->ai == AI_POLICE) {
            nPolice++;
            float tx = P.x, tz = P.z;
            if (P.wanted == 0 || P.dead) {
                if (c->direct) { snapToRoad(c); c->direct = 0; }
                roadStep(c, 10, dt);
                if (pd > 150) c->active = 0;
                continue;
            }
            if (c->roadT > 0) c->roadT -= dt;
            int open = region(P.x, P.z) != 0; /* fora da cidade a policia corta caminho */
            if ((pd < 45 || (open && pd < 170)) && c->roadT <= 0) {
                c->direct = 1;
                float ta = atan2f(tx - c->x, tz - c->z);
                c->a += clampf(wrapA(ta - c->a), -2.6f * dt, 2.6f * dt);
                float want = pd < 7 ? 0 : 24 * (surface(c->x, c->z) == 3 ? 0.35f : surface(c->x, c->z) ? 0.8f : 1);
                c->speed += (want - c->speed) * fminf(1, 2.0f * dt);
                c->x += sinf(c->a) * c->speed * dt; c->z += cosf(c->a) * c->speed * dt;
                pushOut(&c->x, &c->z, 2.0f);
                c->stuckT += dt;
                if (c->stuckT > 1.5f) {
                    if (dist2(c->x, c->z, c->lastX, c->lastZ) < 2 && pd > 9) { c->roadT = 4; snapToRoad(c); c->direct = 0; }
                    c->stuckT = 0; c->lastX = c->x; c->lastZ = c->z;
                }
            } else {
                if (c->direct) { snapToRoad(c); c->direct = 0; }
                roadStep(c, 26, dt);
            }
            /* tiros da policia */
            c->shootT -= dt;
            if (P.wanted >= 2 && pd < 40 && pd > 5 && c->shootT <= 0) {
                c->shootT = 1.6f - P.wanted * 0.18f;
                float a = atan2f(P.x - c->x, P.z - c->z) + frand(-0.06f, 0.06f);
                fireBullet(c->x + sinf(a) * 2.5f, 1.4f, c->z + cosf(a) * 2.5f, a, 70, 0);
            }
        } else if (c->ai == AI_NONE) {
            c->speed -= c->speed * fminf(1, 2.5f * dt);
            c->x += sinf(c->a) * c->speed * dt; c->z += cosf(c->a) * c->speed * dt;
            pushOut(&c->x, &c->z, 2.0f);
            if (pd > 340 && c->model != M_JETSKI) c->active = 0;
        }
    }
    { static float jt = 0; jt += dt; if (jt > 5) { jt = 0; spawnJetskis(); } }
    for (int k = nTraffic; k < NTRAFFIC; k++) { Car *c = freeCar(); if (c) spawnTraffic(c, 150); }

    /* policia aparece conforme o nivel de procurado */
    policeSpawnT -= dt;
    if (P.wanted > 0 && !P.dead && nPolice < P.wanted + (P.wanted >= 4) && policeSpawnT <= 0) {
        spawnPolice(); policeSpawnT = 2.5f;
    }

    /* colisao carro x carro */
    for (int i = 0; i < MAXCARS; i++) {
        Car *a = &cars[i];
        if (!a->active) continue;
        for (int j = i + 1; j < MAXCARS; j++) {
            Car *b = &cars[j];
            if (!b->active) continue;
            float dx = b->x - a->x, dz = b->z - a->z, d = sqrtf(dx * dx + dz * dz);
            if (d < 3.8f && d > 0.001f) {
                float push = (3.8f - d), wa = a->wreck > 0 ? 0 : 0.5f, wb = b->wreck > 0 ? 0 : 0.5f;
                if (wa + wb == 0) continue;
                float s = push / (wa + wb);
                a->x -= dx / d * s * wa; a->z -= dz / d * s * wa;
                b->x += dx / d * s * wb; b->z += dz / d * s * wb;
                int pi = P.inCar;
                if (pi == i || pi == j) {
                    Car *me = &cars[pi], *ot = pi == i ? b : a;
                    float rel = fabsf(me->speed - ot->speed * cosf(me->a - ot->a));
                    if (rel > 10) { me->hp -= rel * 0.4f; ot->hp -= rel * 0.5f; }
                    if (ot->type == CAR_POLICE && ot->wreck <= 0 && P.wanted > 0) hurtPlayer(14 * fminf(dt * 4, 1));
                    me->speed *= 0.6f;
                }
            }
        }
    }
}

/* ------------------------------------------------------------- pedestres */
static void updatePeds(float dt) {
    for (int i = 0; i < MAXPEDS; i++) {
        Ped *p = &peds[i];
        if (!p->active) continue;
        if (!p->alive) {
            p->deadT -= dt;
            if (p->deadT <= 0) { spawnPed(p); }
            continue;
        }
        float tx, tz;
        sidewalkPoint(p->bi, p->bj, p->corner, &tx, &tz);
        float dx = tx - p->x, dz = tz - p->z, d = sqrtf(dx * dx + dz * dz);
        float spd = p->fleeT > 0 ? 7.5f : 1.6f;
        if (p->fleeT > 0) p->fleeT -= dt;
        if (d < 0.3f) p->corner = p->cw ? (p->corner + 1) % 4 : (p->corner + 3) % 4;
        else {
            float s = fminf(spd * dt, d);
            p->x += dx / d * s; p->z += dz / d * s;
            p->a = atan2f(dx, dz);
            p->anim += spd * dt * 3.2f;
        }
        /* atropelamentos */
        for (int k = 0; k < MAXCARS; k++) {
            Car *c = &cars[k];
            if (!c->active || c->wreck > 0) continue;
            if (fabsf(c->speed) > 4 && dist2(c->x, c->z, p->x, p->z) < 2.3f) {
                killPed(p, k == P.inCar);
                break;
            }
        }
    }
}

/* ---------------------------------------------------------------- balas */
static void updateBullets(float dt) {
    for (int i = 0; i < MAXBUL; i++) {
        Bullet *b = &buls[i];
        if (!b->active) continue;
        b->life -= dt;
        if (b->life <= 0) { b->active = 0; continue; }
        for (int s = 0; s < 4 && b->active; s++) {
            b->x += b->vx * dt / 4; b->z += b->vz * dt / 4;
            if (insideBuilding(b->x, b->y, b->z)) {
                for (int k = 0; k < 3; k++) particle(b->x, b->y, b->z, 2, 2, 0.8f, 0.8f, 0.6f, 0.3f, 0.12f);
                b->active = 0; break;
            }
            if (b->fromPlayer) {
                for (int k = 0; k < MAXPEDS; k++) {
                    Ped *p = &peds[k];
                    if (p->active && p->alive && dist2(p->x, p->z, b->x, b->z) < 0.7f) { killPed(p, 1); b->active = 0; break; }
                }
                if (!b->active) break;
                if (b->x > SHORE && shootShark(b->x, b->z)) { b->active = 0; break; }
                for (int k = 0; k < MAXCARS; k++) {
                    Car *c = &cars[k];
                    if (c->active && c->wreck <= 0 && k != P.inCar && dist2(c->x, c->z, b->x, b->z) < 2.0f) {
                        c->hp -= 12; b->active = 0;
                        for (int q = 0; q < 4; q++) particle(b->x, b->y, b->z, 3, 3, 1, 0.9f, 0.4f, 0.25f, 0.12f);
                        if (c->ai == AI_TRAFFIC) c->speed = 20;
                        break;
                    }
                }
            } else if (!P.dead) {
                float r = P.inCar >= 0 ? 2.0f : 0.8f;
                if (dist2(P.x, P.z, b->x, b->z) < r) {
                    if (P.inCar >= 0) { cars[P.inCar].hp -= 7; hurtPlayer(2); }
                    else { hurtPlayer(7); for (int q = 0; q < 6; q++) particle(P.x, 1.2f, P.z, 2, 3, 0.7f, 0, 0, 0.6f, 0.15f); }
                    b->active = 0;
                }
            }
        }
    }
}

/* -------------------------------------------------------------- jogador */
static void toggleCar(void) {
    if (P.dead) return;
    if (P.inCar >= 0) {
        Car *c = &cars[P.inCar];
        if (fabsf(c->speed) > 8) return;
        c->ai = AI_NONE;
        P.a = c->a;
        P.x = c->x - cosf(c->a) * 2.2f; P.z = c->z + sinf(c->a) * 2.2f; /* sai pela esquerda */
        pushOut(&P.x, &P.z, 0.5f);
        P.inCar = -1;
        if (B.inCar) { /* parceiro desce pelo outro lado */
            B.inCar = 0; B.a = c->a; B.amp = 0;
            B.x = c->x + cosf(c->a) * 2.2f; B.z = c->z - sinf(c->a) * 2.2f;
            pushOut(&B.x, &B.z, 0.45f);
        }
        return;
    }
    int best = -1; float bd = 5.5f;
    for (int i = 0; i < MAXCARS; i++) {
        Car *c = &cars[i];
        if (!c->active || c->wreck > 0) continue;
        if (P.swim && c->model != M_JETSKI) continue;   /* nadando so da pra subir no jetski */
        float d = dist2(c->x, c->z, P.x, P.z);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return;
    Car *c = &cars[best];
    if (c->type == CAR_POLICE) { addCrime(3); say("VIATURA ROUBADA!"); }
    else if (c->ai == AI_TRAFFIC) {
        /* motorista expulso foge */
        for (int i = 0; i < MAXPEDS; i++)
            if (!peds[i].active || (!peds[i].alive && peds[i].deadT < 9)) {
                spawnPed(&peds[i]);
                peds[i].bi = (int)clampf(c->x / CELL, 0, N - 1); peds[i].bj = (int)clampf(c->z / CELL, 0, N - 1);
                peds[i].x = c->x + cosf(c->a) * 2.2f; peds[i].z = c->z - sinf(c->a) * 2.2f; peds[i].fleeT = 8;
                break;
            }
        if (P.wanted == 0 && rand() % 3 == 0) addCrime(1);
    }
    c->ai = AI_PLAYER; c->direct = 0;
    P.inCar = best;
    if (c->model == M_JETSKI) say("JETSKI! W ACELERA, A/D VIRA");
    if (!B.inCar && !B.dead) { /* parceiro pula pra dentro */
        for (int q = 0; q < 8; q++) particle(B.x, 1, B.z, 2, 3, 0.95f, 0.95f, 0.95f, 0.4f, 0.2f);
        B.inCar = 1;
    }
}

static void updatePlayer(float dt, const Uint8 *k, float mdx, int fire) {
    if (P.dead) {
        P.deadT -= dt;
        if (P.deadT <= 0) respawnPlayer();
        return;
    }
    if (P.hurtT > 0) P.hurtT -= dt;
    float turnKeys = (k[SDL_SCANCODE_LEFT] ? 1.f : 0.f) - (k[SDL_SCANCODE_RIGHT] ? 1.f : 0.f);

    if (P.inCar >= 0) {
        Car *c = &cars[P.inCar];
        float acc = 0;
        int fw = k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP], bk = k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN];
        const CarModel *m = &MODELS[c->model];
        int surf = surface(c->x, c->z);
        int jet = c->model == M_JETSKI;
        float grip = surf == 1 ? 0.68f : surf == 2 ? 0.75f : surf == 3 ? 0.3f : 1.0f; /* areia e agua seguram o carro */
        if (jet) grip = surf == 3 ? 1.0f : 0.1f;                                      /* jetski: so na agua */
        if (fw) acc = m->acc * (jet ? (surf == 3 ? 1.0f : 0.2f) : surf ? 0.75f : 1.0f);
        if (bk) acc = c->speed > 0.5f ? -45 : -16;
        c->speed += acc * dt;
        if (!fw && !bk) c->speed -= c->speed * fminf(1, 0.9f * dt);
        c->speed -= c->speed * 0.25f * dt;
        if (c->speed > m->top * grip) c->speed -= (c->speed - m->top * grip) * fminf(1, 2.5f * dt);
        c->speed = clampf(c->speed, -14, m->top);
        float as = fabsf(c->speed);
        if (surf == 1 || surf == 2) {   /* poeira de areia */
            if (as > 6 && frand(0, 1) < dt * as * 0.6f)
                particle(c->x - sinf(c->a) * 2.3f, 0.4f, c->z - cosf(c->a) * 2.3f, 1.2f, 1.5f,
                         surf == 1 ? 0.92f : 0.85f, surf == 1 ? 0.84f : 0.66f, surf == 1 ? 0.6f : 0.42f, 0.9f, 0.35f);
        } else if (jet && surf == 3) {   /* rastro e jato d'agua do jetski */
            if (as > 3 && frand(0, 1) < dt * (as * 1.2f + 4)) {
                float bx = c->x - sinf(c->a) * 1.6f, bz = c->z - cosf(c->a) * 1.6f;
                particle(bx + frand(-0.3f, 0.3f), 0.3f + waveH(bx, bz), bz + frand(-0.3f, 0.3f), 1.5f, 3 + as * 0.12f, 0.85f, 0.95f, 1, 0.7f, 0.22f);
            }
            if (as > 12 && frand(0, 1) < dt * 10) {  /* spray dos lados */
                float rx = cosf(c->a), rz = -sinf(c->a), sd = frand(0, 1) < 0.5f ? 1 : -1;
                particle(c->x + rx * sd * 0.7f, 0.3f, c->z + rz * sd * 0.7f, 2.5f, 3, 0.9f, 0.97f, 1, 0.5f, 0.18f);
            }
        } else if (surf == 3 && as > 1 && frand(0, 1) < dt * (as + 4)) {  /* espirros d'agua */
            particle(c->x + frand(-1, 1), 0.3f, c->z + frand(-1, 1), 2.5f, 4, 0.75f, 0.88f, 1, 0.6f, 0.25f);
        }
        float steer = (k[SDL_SCANCODE_A] ? 1.f : 0.f) - (k[SDL_SCANCODE_D] ? 1.f : 0.f) + turnKeys;
        float sf = clampf(c->speed / 9, -1, 1);
        float turn = steer * m->turn * sf * dt;
        if (k[SDL_SCANCODE_SPACE]) { turn *= 1.6f; c->speed -= c->speed * fminf(1, 1.8f * dt); }
        c->a = wrapA(c->a + turn);
        c->x += sinf(c->a) * c->speed * dt; c->z += cosf(c->a) * c->speed * dt;
        if (pushOut(&c->x, &c->z, jet ? 1.2f : 2.0f)) {
            if (fabsf(c->speed) > 12 && !jet) {
                c->hp -= fabsf(c->speed) * 0.6f;
                for (int q = 0; q < 8; q++) particle(c->x + sinf(c->a) * 2, 1, c->z + cosf(c->a) * 2, 4, 4, 1, 0.8f, 0.3f, 0.3f, 0.12f);
            }
            c->speed *= -0.3f;
        }
        P.x = c->x; P.z = c->z; P.a = c->a; P.swim = 0;
        P.stam = fminf(100, P.stam + 22 * dt);
        if (c->wreck > 0) { P.inCar = -1; }
    } else {
        P.a = wrapA(P.a - mdx * 0.0035f + turnKeys * 2.5f * dt);
        float fx = sinf(P.a), fz = cosf(P.a), rx = -fz, rz = fx;
        float mv = (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP] ? 1.f : 0.f) - (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN] ? 1.f : 0.f);
        float st = (k[SDL_SCANCODE_D] ? 1.f : 0.f) - (k[SDL_SCANCODE_A] ? 1.f : 0.f);
        int sprint = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
        float spd = sprint ? 11 : 5.5f;
        int fs = surface(P.x, P.z);
        int wasSwim = P.swim;
        P.swim = P.x > SWIM_AT;
        if (P.swim && P.x < SHORE + 30) {   /* arrebentacao: a onda empurra pra areia */
            float c = (sinf(wavePhase(P.x, P.z)) + 1) * 0.5f;
            P.x -= c * c * 1.6f * dt;
        }
        if (P.swim) {
            spd = sprint && P.stam > 0 ? 6.5f : 3.6f;  /* nado: shift = braçada forte */
            if (!wasSwim) {
                for (int q = 0; q < 25; q++) particle(P.x, 0.2f, P.z, 3, 5, 0.8f, 0.92f, 1, 0.7f, 0.22f);
                if (P.stam > 30) say("NADANDO! SHIFT = BRACADA FORTE");
            }
        } else if (fs == 3) spd *= 0.45f; else if (fs) spd *= 0.85f;
        float vx = fx * mv + rx * st, vz = fz * mv + rz * st, l = sqrtf(vx * vx + vz * vz);
        if (l > 0) { P.x += vx / l * spd * dt; P.z += vz / l * spd * dt; P.anim += spd * dt * (P.swim ? 1.3f : 2.2f); }
        else if (P.swim) P.anim += dt * 1.5f; /* boiando */
        else P.anim *= 0.8f;
        /* folego: gasta nadando, recupera em terra */
        if (P.swim) {
            float far = (P.x - SWIM_AT) / (SWIM_LIM - SWIM_AT); /* mar aberto cansa mais */
            P.stam -= ((l > 0 ? (sprint ? 9.0f : 3.5f) : 1.2f) + far * 3) * dt;
            if (l > 0 && frand(0, 1) < dt * (sprint ? 14 : 7))
                particle(P.x + sinf(P.a) * 0.9f, 0.1f, P.z + cosf(P.a) * 0.9f, 1.5f, 3, 0.85f, 0.95f, 1, 0.5f, 0.18f);
            if (P.stam <= 0) {
                P.stam = 0; P.drownT += dt;
                if (P.drownT > 0.5f) { P.drownT = 0; hurtPlayer(6); say("VOCE ESTA SE AFOGANDO! VOLTE PRA AREIA!"); }
            }
        } else {
            P.stam = fminf(100, P.stam + 22 * dt); P.drownT = 0;
        }
        pushOut(&P.x, &P.z, 0.5f);
        /* empurrado por carros */
        for (int i = 0; i < MAXCARS; i++) {
            Car *c = &cars[i];
            if (!c->active) continue;
            float dx = P.x - c->x, dz = P.z - c->z, d = sqrtf(dx * dx + dz * dz);
            if (d < 2.4f && d > 0.001f) {
                if (fabsf(c->speed) > 7 && c->wreck <= 0) {
                    hurtPlayer(fabsf(c->speed) * 1.3f);
                    for (int q = 0; q < 10; q++) particle(P.x, 1, P.z, 3, 4, 0.7f, 0, 0, 0.7f, 0.15f);
                    c->speed *= 0.3f;
                }
                P.x = c->x + dx / d * 2.4f; P.z = c->z + dz / d * 2.4f;
            }
        }
        pushOut(&P.x, &P.z, 0.5f);
        /* tiro com mira automatica */
        P.cd -= dt;
        if (fire && P.cd <= 0 && !P.swim) {
            P.cd = 0.16f;
            float aim = P.a, bestD = 0.35f;
            for (int i = 0; i < MAXPEDS; i++) {
                Ped *p = &peds[i];
                if (!p->active || !p->alive) continue;
                float d = dist2(p->x, p->z, P.x, P.z);
                if (d > 35) continue;
                float an = atan2f(p->x - P.x, p->z - P.z), df = fabsf(wrapA(an - P.a));
                if (df < bestD) { bestD = df; aim = an; }
            }
            for (int i = 0; i < MAXCARS; i++) {
                Car *c = &cars[i];
                if (!c->active || c->wreck > 0 || c->type != CAR_POLICE) continue;
                float d = dist2(c->x, c->z, P.x, P.z);
                if (d > 40) continue;
                float an = atan2f(c->x - P.x, c->z - P.z), df = fabsf(wrapA(an - P.a));
                if (df < bestD) { bestD = df; aim = an; }
            }
            fireBullet(P.x + sinf(aim) * 0.7f, 1.4f, P.z + cosf(aim) * 0.7f, aim + frand(-0.02f, 0.02f), 120, 1);
            particle(P.x + sinf(aim) * 0.9f, 1.4f, P.z + cosf(aim) * 0.9f, 0.5f, 0.5f, 1, 0.9f, 0.3f, 0.06f, 0.25f);
            for (int i = 0; i < MAXPEDS; i++)
                if (peds[i].alive && dist2(peds[i].x, peds[i].z, P.x, P.z) < 30) peds[i].fleeT = 6;
        }
    }

    /* chegada numa nova regiao */
    {
        int zn = region(P.x, P.z);
        if (zn != zone) {
            static const char *zm[] = {"CENTRO DA CIDADE", "PRAIA", "DESERTO"};
            if (zone >= 0) say(zm[zn]);
            zone = zn;
        }
    }

    /* coletaveis */
    for (int i = 0; i < MAXPICK; i++) {
        Pickup *q = &picks[i];
        if (dist2(q->x, q->z, P.x, P.z) < (P.inCar >= 0 ? 3.0f : 1.6f)) {
            if (q->kind == 0) { P.money += 100; say("+$100"); }
            else { if (P.hp >= 100) continue; P.hp = fminf(100, P.hp + 50); say("VIDA +50"); }
            randomSidewalk(&q->x, &q->z);
        }
    }

    /* missao */
    if (mState == 0 && dist2(mX, mZ, P.x, P.z) < 3.5f) {
        mState = 1;
        do randomSidewalk(&dX, &dZ); while (dist2(dX, dZ, P.x, P.z) < 160);
        mTime = dist2(dX, dZ, P.x, P.z) / 11 + 20;
        say("ENCOMENDA COLETADA! LEVE AO PONTO VERDE");
    } else if (mState == 1) {
        mTime -= dt;
        if (dist2(dX, dZ, P.x, P.z) < 4.5f) {
            int r = 500 + (int)mTime * 10;
            P.money += r;
            char b[64]; snprintf(b, sizeof b, "ENTREGA FEITA! +$%d", r); say(b);
            newMission();
        } else if (mTime <= 0) { say("TEMPO ESGOTADO - MISSAO FALHOU"); newMission(); }
    }

    /* procurado: decai se a policia estiver longe */
    if (P.wanted > 0) {
        float nearest = 1e9f;
        for (int i = 0; i < MAXCARS; i++)
            if (cars[i].active && cars[i].type == CAR_POLICE && cars[i].wreck <= 0 && i != P.inCar)
                nearest = fminf(nearest, dist2(cars[i].x, cars[i].z, P.x, P.z));
        if (nearest > 70) P.wantedT += dt; else P.wantedT = 0;
        if (P.wantedT > 10) {
            P.wanted--; P.wantedT = 0; P.crime = P.wanted > 0 ? (P.wanted - 1) * 3 : 0;
            if (P.wanted == 0) say("VOCE DESPISTOU A POLICIA");
        }
        /* preso: policia parada do seu lado */
        int cop = 0;
        float mySpd = P.inCar >= 0 ? fabsf(cars[P.inCar].speed) : 0;
        for (int i = 0; i < MAXCARS; i++)
            if (cars[i].active && cars[i].type == CAR_POLICE && cars[i].wreck <= 0 && i != P.inCar &&
                dist2(cars[i].x, cars[i].z, P.x, P.z) < 7 && fabsf(cars[i].speed) < 4 && mySpd < 2) cop = 1;
        if (cop) P.bustT += dt; else P.bustT = fmaxf(0, P.bustT - dt);
        if (P.bustT > 3) {
            P.dead = 2; P.deadT = 4; P.money = P.money * 7 / 10;
            if (P.inCar >= 0) { cars[P.inCar].ai = AI_NONE; P.inCar = -1; }
            say("");
        }
    }
    if (P.hp <= 0 && !P.dead) {
        P.dead = 1; P.deadT = 4; P.money = P.money > 200 ? P.money - 200 : 0;
        if (P.inCar >= 0) { cars[P.inCar].ai = AI_NONE; P.inCar = -1; }
        for (int q = 0; q < 25; q++) particle(P.x, 1, P.z, 3, 4, 0.7f, 0, 0, 1, 0.18f);
    }
}

static void updateParts(float dt) {
    for (int i = 0; i < MAXPART; i++) {
        Part *p = &parts[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0) { p->active = 0; continue; }
        p->vy -= 12 * dt;
        p->x += p->vx * dt; p->y += p->vy * dt; p->z += p->vz * dt;
        if (p->y < 0.1f) { p->y = 0.1f; p->vy *= -0.3f; p->vx *= 0.6f; p->vz *= 0.6f; }
    }
}

/* ------------------------------------------------------------- renderizar */
static void shadowQuad(float x, float z, float a, float hw, float hl) {
    float y = groundY(x, z) + 0.04f, c = cosf(a), s = sinf(a);
    glBegin(GL_QUADS);
    float px[4] = {-hw, hw, hw, -hw}, pz[4] = {-hl, -hl, hl, hl};
    for (int i = 0; i < 4; i++) glVertex3f(x + px[i] * c + pz[i] * s, y, z - px[i] * s + pz[i] * c);
    glEnd();
}

static void beam(float x, float z, float r, float g, float b) {
    glColor4f(r, g, b, 0.28f);
    float w = 1.2f + 0.2f * sinf(gtime * 4);
    box(x - w, 0, z - w, x + w, 90, z + w);
    glColor4f(r, g, b, 0.5f);
    quadY(x - 3, z - 3, x + 3, z + 3, groundY(x, z) + 0.05f);
}

static void star(float cx, float cy, float r, int filled) {
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int i = 0; i <= 10; i++) {
        float a = -PI / 2 + i * PI / 5, rr = (i & 1) ? r * 0.45f : r;
        glVertex2f(cx + cosf(a) * rr, cy + sinf(a) * rr);
    }
    glEnd();
    (void)filled;
}

static void rect(float x, float y, float w, float h) {
    glBegin(GL_QUADS); glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h); glEnd();
}

static void updateCamera(float dt) {
    float tx = P.x, tz = P.z, ta = P.a, dist = 7, h = 3.6f, rate = 12;
    if (P.inCar >= 0) {
        Car *c = &cars[P.inCar];
        dist = 12 + fabsf(c->speed) * 0.08f; h = 5.5f; rate = 4;
        if (c->speed < -3) ta = c->a; /* mantem a camera atras mesmo de re */
    }
    camA += wrapA(ta - camA) * fminf(1, rate * dt);
    float wx = tx - sinf(camA) * dist, wz = tz - cosf(camA) * dist, wy = h;
    /* evita a camera dentro de predios */
    for (int i = 1; i <= 20; i++) {
        float t = i / 20.0f;
        float sx = tx + (wx - tx) * t, sz = tz + (wz - tz) * t, sy = 1.8f + (wy - 1.8f) * t;
        if (insideBuilding(sx, sy, sz)) {
            t = (i - 1) / 20.0f;
            wx = tx + (wx - tx) * t; wz = tz + (wz - tz) * t; wy = 1.8f + (wy - 1.8f) * t + 1.0f;
            break;
        }
    }
    float s = fminf(1, 10 * dt);
    camX += (wx - camX) * s; camY += (wy - camY) * s; camZ += (wz - camZ) * s;
}

static float smooth01(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }

/* ceu estrelado e lua (sem neblina, sempre atras de tudo) */
static void drawSky(float night) {
    if (night < 0.02f) return;
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDepthMask(GL_FALSE); glEnable(GL_BLEND);
    glPushMatrix(); glTranslatef(camX, camY, camZ);
    glPointSize(2);
    glBegin(GL_POINTS);
    unsigned int seed = 12345;
    for (int i = 0; i < 400; i++) {
        seed = seed * 1103515245u + 12345u; float u = (seed >> 8 & 0xffff) / 65535.0f;
        seed = seed * 1103515245u + 12345u; float v = (seed >> 8 & 0xffff) / 65535.0f;
        seed = seed * 1103515245u + 12345u; float w = (seed >> 8 & 0xffff) / 65535.0f;
        float th = u * 2 * PI, el = 0.08f + v * 1.4f;
        float tw = 0.6f + 0.4f * sinf(gtime * (1 + w * 3) + i);
        glColor4f(1, 1, 0.95f, night * tw * (0.4f + w * 0.6f));
        glVertex3f(cosf(th) * cosf(el) * 300, sinf(el) * 300, sinf(th) * cosf(el) * 300);
    }
    glEnd();
    /* lua: disco com halo */
    float mx = -150, my = 160, mz = 200;
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(0.95f, 0.95f, 0.85f, night); glVertex3f(mx, my, mz);
    for (int i = 0; i <= 24; i++) { float t = i * 2 * PI / 24; glVertex3f(mx + cosf(t) * 14, my + sinf(t) * 14, mz - cosf(t) * 4); }
    glEnd();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(0.6f, 0.65f, 0.8f, 0.35f * night); glVertex3f(mx, my, mz);
    glColor4f(0.6f, 0.65f, 0.8f, 0);
    for (int i = 0; i <= 24; i++) { float t = i * 2 * PI / 24; glVertex3f(mx + cosf(t) * 45, my + sinf(t) * 45, mz - cosf(t) * 12); }
    glEnd();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPopMatrix();
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_FOG); glEnable(GL_LIGHTING);
}

/* circulo de luz no chao (mistura aditiva) */
static void lightPool(float x, float y, float z, float rad, float r, float g, float b, float a) {
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(r, g, b, a); glVertex3f(x, y, z);
    glColor4f(r, g, b, 0);
    for (int i = 0; i <= 16; i++) { float t = i * 2 * PI / 16; glVertex3f(x + cosf(t) * rad, y, z + sinf(t) * rad); }
    glEnd();
}

/* altura + normal da agua num ponto, cor com espuma nas cristas */
static void waveVertex(float x, float z, float base) {
    const float e = 0.6f;
    float h = waveH(x, z);
    float nx = waveH(x - e, z) - waveH(x + e, z), nz = waveH(x, z - e) - waveH(x, z + e);
    glNormal3f(nx, 2 * e, nz);
    float d = x - SHORE, c = (sinf(wavePhase(x, z)) + 1) * 0.5f;
    float foam = 0;
    if (d < 32) foam = smooth01(0.8f, 0.97f, c) * (d < 4 ? 1 : 1 - (d - 4) / 28);   /* arrebentacao */
    foam = fmaxf(foam, smooth01(0.2f, 0.55f, h) * 0.5f);
    float deep = fminf(1, d / 40);
    float r = 0.16f - 0.08f * deep, g = 0.55f - 0.15f * deep, b = 0.7f - 0.1f * deep;    /* raso e mais claro */
    glColor4f(r + (0.95f - r) * foam, g + (0.97f - g) * foam, b + (1 - b) * foam, 1);
    glVertex3f(x, base + h, z);
}

static void drawWaves(void) {
    float z0 = fmaxf(-ROAD / 2 - 60, P.z - 190), z1 = fminf(DESERT_END + 60, P.z + 190);
    float xs[64]; int nx = 0;
    for (float x = SHORE; x < SHORE + 40 && nx < 64; x += 2) xs[nx++] = x;
    for (float x = SHORE + 40; x <= SHORE + 165 && nx < 64; x += 5) xs[nx++] = x;
    const float dz = 4, base = -0.05f;
    glEnable(GL_LIGHTING);
    for (int i = 0; i + 1 < nx; i++) {
        glBegin(GL_QUAD_STRIP);
        for (float z = z0; z <= z1; z += dz) { waveVertex(xs[i], z, base); waveVertex(xs[i + 1], z, base); }
        glEnd();
    }
    /* agua subindo e descendo na areia, com uma linha de espuma na ponta */
    glDisable(GL_LIGHTING); glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    float lb = 0.25f + 0.75f * dayL;
    glBegin(GL_QUAD_STRIP);
    for (float z = z0; z <= z1; z += dz) {
        float sw = swash(z);
        glColor4f(0.25f * lb, 0.6f * lb, 0.75f * lb, 0.5f); glVertex3f(SHORE - sw + 0.5f, 0.0f, z);
        glColor4f(0.16f * lb, 0.55f * lb, 0.7f * lb, 0.9f); glVertex3f(SHORE + 0.3f, -0.03f, z);
    }
    glEnd();
    glBegin(GL_QUAD_STRIP);
    for (float z = z0; z <= z1; z += dz) {
        float sw = swash(z), a = 0.75f * (0.4f + 0.6f * (sinf(WAVE_W * 0.5f * gtime + z * 0.05f + 0.6f) * 0.5f + 0.5f));
        glColor4f(lb, lb, lb, a); glVertex3f(SHORE - sw - 0.4f, 0.01f, z);
        glColor4f(lb, lb, lb, 0); glVertex3f(SHORE - sw + 1.4f, 0.01f, z);
    }
    glEnd();
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_LIGHTING);
}

static void render(void) {
    /* luz do momento do dia */
    float h = clockH;
    dayL = smooth01(5, 7, h) - smooth01(18, 20, h);
    duskL = fmaxf(0, 1 - fabsf(h - 6.2f) / 1.3f) + fmaxf(0, 1 - fabsf(h - 19) / 1.3f);
    float night = 1 - dayL;
    float sky[4] = {0.02f + 0.53f * dayL + 0.45f * duskL, 0.03f + 0.72f * dayL + 0.2f * duskL, 0.09f + 0.86f * dayL + 0.05f * duskL, 1};
    for (int i = 0; i < 3; i++) sky[i] = fminf(1, sky[i]);
    float amb[4] = {0.2f + 0.25f * dayL, 0.2f + 0.25f * dayL, 0.3f + 0.2f * dayL, 1};
    float dif[4] = {0.18f + 0.57f * dayL + 0.25f * duskL, 0.2f + 0.52f * dayL + 0.1f * duskL, 0.32f + 0.33f * dayL, 1};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    glFogfv(GL_FOG_COLOR, sky);

    glViewport(0, 0, winW, winH);
    glClearColor(sky[0], sky[1], sky[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(65, (double)winW / winH, 0.3, 800);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    gluLookAt(camX, camY, camZ, P.x, 1.6 + (P.inCar >= 0 ? 0.8 : 0), P.z, 0, 1, 0);

    float lp[4] = {0.4f, 1.0f, 0.25f, 0};
    glLightfv(GL_LIGHT0, GL_POSITION, lp);
    glEnable(GL_LIGHTING); glEnable(GL_DEPTH_TEST); glEnable(GL_FOG);

    drawSky(night);
    glCallList(cityList);
    if (dayL < 0.45f) { glDisable(GL_LIGHTING); glCallList(nightList); glEnable(GL_LIGHTING); } /* janelas acesas */

    /* sombras */
    glDisable(GL_LIGHTING); glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    glColor4f(0, 0, 0, 0.35f);
    for (int i = 0; i < MAXCARS; i++) if (cars[i].active && cars[i].model != M_JETSKI) shadowQuad(cars[i].x, cars[i].z, cars[i].a, 1.3f, 2.5f);
    for (int i = 0; i < MAXPEDS; i++) if (peds[i].active && peds[i].alive) shadowQuad(peds[i].x, peds[i].z, peds[i].a, 0.45f, 0.45f);
    if (P.inCar < 0 && !P.dead && !P.swim) shadowQuad(P.x, P.z, P.a, 0.45f, 0.45f);
    if (!B.inCar && !B.swim && !B.dead) shadowQuad(B.x, B.z, B.a, 0.4f, 0.3f);
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_LIGHTING);

    for (int i = 0; i < MAXCARS; i++) if (cars[i].active) drawCar(&cars[i]);
    if (P.inCar >= 0 && cars[P.inCar].model == M_JETSKI) {   /* piloto em pe no jetski, parceiro na garupa */
        Car *c = &cars[P.inCar];
        float fx = sinf(c->a), fz = cosf(c->a), y = waveH(c->x, c->z) + 0.45f;
        glPushMatrix(); glTranslatef(0, y, 0);
        drawHuman(c->x + fx * 0.05f, c->z + fz * 0.05f, c->a, 0, 0.95f, 0.95f, 0.95f, 0.2f, 0.3f, 0.6f, 0);
        glPopMatrix();
        if (B.inCar && !B.dead) {
            glPushMatrix(); glTranslatef(c->x - fx * 0.85f, y - 0.5f, c->z - fz * 0.85f); glRotatef(c->a * 57.29578f, 0, 1, 0);
            glScalef(0.36f, 0.36f, 0.36f);
            drawMascot(gtime * 9, 0, 0, 0, c->speed < 3 ? 1 : 0);
            glPopMatrix();
        }
    }
    for (int i = 0; i < MAXPEDS; i++) {
        Ped *p = &peds[i];
        if (!p->active) continue;
        if (p->alive) drawHuman(p->x, p->z, p->a, p->anim, p->sr, p->sg, p->sb, p->pr, p->pg, p->pb, 0);
        else drawHuman(p->x, p->z, p->a, 0, p->sr * 0.6f + 0.3f, p->sg * 0.3f, p->sb * 0.3f, p->pr, p->pg, p->pb, 1);
    }
    if (P.inCar < 0 && P.swim && !P.dead) {
        const Uint8 *ks = SDL_GetKeyboardState(NULL);
        int mv = ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_UP] || ks[SDL_SCANCODE_DOWN];
        drawSwimmer(P.x, P.z, P.a, P.anim, mv);
    } else if (P.inCar < 0) drawHuman(P.x, P.z, P.a, P.anim, 0.95f, 0.95f, 0.95f, 0.2f, 0.3f, 0.6f, P.dead == 1);
    if (B.dead) {                      /* afundando depois da mordida */
        float sink = (15 - B.deadT) * 0.5f;
        if (sink < 2.5f) {
            glPushMatrix(); glTranslatef(B.x, -0.3f - sink, B.z);
            glRotatef(B.a * 57.29578f, 0, 1, 0); glRotatef(-80, 1, 0, 0);
            glScalef(0.5f, 0.5f, 0.5f); glTranslatef(0, -2.25f, 0);
            drawMascot(0, 0, 0, 0, 0);
            glPopMatrix();
        }
    } else if (!B.inCar && B.swim) {   /* nadando: deitado na agua, so costas, cabeca e bracos aparecem */
        int mv = B.amp > 0.2f;
        glPushMatrix(); glTranslatef(B.x, (mv ? -0.07f : -0.42f) + 0.06f * sinf(gtime * 3) + waveH(B.x, B.z), B.z);
        glRotatef(B.a * 57.29578f, 0, 1, 0); glRotatef(mv ? 78 : 20, 1, 0, 0);
        glScalef(0.5f, 0.5f, 0.5f); glTranslatef(0, -2.25f, 0);
        drawMascot(gtime * 9, 0, B.anim, B.amp, 2);
        glPopMatrix();
    } else if (!B.inCar) {
        glPushMatrix(); glTranslatef(B.x, groundY(B.x, B.z), B.z); glRotatef(B.a * 57.29578f, 0, 1, 0);
        glScalef(0.5f, 0.5f, 0.5f);
        drawMascot(gtime * 9, 0, B.anim, B.amp, B.waveT > 0);
        glPopMatrix();
    }
    if (P.x > EDGE - 150)
        for (int i = 0; i < NSHARK; i++) drawShark(&sharks[i]);
    /* boias balancando */
    if (P.x > EDGE - 100)
        for (float z = -ROAD / 2; z < DESERT_END; z += 18) {
            float by = waveH(BUOY_X, z) - 0.05f;
            glColor3f(0.95f, 0.3f, 0.05f); cbox(BUOY_X, 0.25f + by, z, 0.8f, 0.6f, 0.8f);
            glColor3f(0.95f, 0.95f, 0.95f); cbox(BUOY_X, 0.65f + by, z, 0.5f, 0.25f, 0.5f);
        }
    for (int i = 0; i < NSUN; i++) /* banhistas deitados */
        if (sun[i].x > 0 && dist2(sun[i].x, sun[i].z, P.x, P.z) < 250)
            drawHuman(sun[i].x, sun[i].z, sun[i].a, 0, 0.9f, 0.72f, 0.55f, sun[i].sr, sun[i].sg, sun[i].sb, 1);
    /* ondas: superficie animada perto do jogador */
    if (P.x > EDGE - 180) drawWaves();

    /* coletaveis */
    for (int i = 0; i < MAXPICK; i++) {
        Pickup *q = &picks[i];
        float y = groundY(q->x, q->z) + 1.0f + 0.25f * sinf(gtime * 3 + i);
        glPushMatrix(); glTranslatef(q->x, y, q->z); glRotatef(gtime * 120, 0, 1, 0);
        if (q->kind == 0) {
            glColor3f(0.1f, 0.75f, 0.2f); cbox(0, 0, 0, 0.9f, 0.5f, 0.5f);
            glColor3f(0.8f, 1.0f, 0.8f); cbox(0, 0, 0, 0.3f, 0.52f, 0.52f);
        } else {
            glColor3f(0.95f, 0.95f, 0.95f); cbox(0, 0, 0, 0.8f, 0.8f, 0.8f);
            glColor3f(0.9f, 0.1f, 0.1f); cbox(0, 0, 0, 0.82f, 0.25f, 0.6f); cbox(0, 0, 0, 0.82f, 0.6f, 0.25f);
        }
        glPopMatrix();
    }
    if (mState == 0) {
        glPushMatrix(); glTranslatef(mX, groundY(mX, mZ) + 0.9f + 0.2f * sinf(gtime * 3), mZ); glRotatef(gtime * 90, 0, 1, 0);
        glColor3f(0.75f, 0.55f, 0.25f); cbox(0, 0, 0, 1.1f, 0.8f, 0.8f);
        glColor3f(0.95f, 0.85f, 0.3f); cbox(0, 0, 0, 1.12f, 0.15f, 0.82f);
        glPopMatrix();
    }

    /* balas e particulas (sem luz) */
    glDisable(GL_LIGHTING);
    glColor3f(1, 0.95f, 0.4f);
    for (int i = 0; i < MAXBUL; i++)
        if (buls[i].active) {
            Bullet *b = &buls[i];
            float l = 1.0f / 120;
            glBegin(GL_LINES); glVertex3f(b->x, b->y, b->z); glVertex3f(b->x - b->vx * l * 1.5f, b->y, b->z - b->vz * l * 1.5f); glEnd();
        }
    for (int i = 0; i < MAXPART; i++)
        if (parts[i].active) {
            Part *p = &parts[i];
            glColor3f(p->r, p->g, p->b);
            cbox(p->x, p->y, p->z, p->size, p->size, p->size);
        }

    /* luzes da noite: lampadas, poças de luz dos postes e farois */
    if (night > 0.3f) {
        float nl = (night - 0.3f) / 0.7f;
        glDisable(GL_LIGHTING);
        glColor3f(1, 0.92f, 0.6f);
        for (int i = 0; i < nLamp; i++)
            if (dist2(lampX[i], lampZ[i], P.x, P.z) < 300) {
                float by = groundY(lampX[i], lampZ[i]) > 0 ? 0.25f : 0;
                cbox(lampX[i], by + 6.0f, lampZ[i], 0.45f, 0.12f, 0.45f);
            }
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); glDepthMask(GL_FALSE);
        for (int i = 0; i < nLamp; i++)
            if (dist2(lampX[i], lampZ[i], P.x, P.z) < 220) {
                lightPool(lampX[i], 0.28f, lampZ[i], 10, 1, 0.8f, 0.45f, 0.3f * nl);
                /* brilho em volta da lampada */
                glBegin(GL_TRIANGLE_FAN);
                glColor4f(1, 0.85f, 0.5f, 0.45f * nl); glVertex3f(lampX[i], 6.1f, lampZ[i]);
                glColor4f(1, 0.85f, 0.5f, 0);
                for (int k = 0; k <= 12; k++) { float t = k * 2 * PI / 12; glVertex3f(lampX[i] + cosf(t) * 1.6f, 6.1f + sinf(t) * 1.6f, lampZ[i]); }
                glEnd();
            }
        for (int i = 0; i < MAXCARS; i++) {   /* facho dos farois no chao */
            Car *c = &cars[i];
            if (!c->active || c->wreck > 0 || c->model == M_JETSKI || dist2(c->x, c->z, P.x, P.z) > 200) continue;
            float fx = sinf(c->a), fz = cosf(c->a), rx = cosf(c->a), rz = -sinf(c->a);
            float hl = MODELS[c->model].len / 2, y = groundY(c->x, c->z) + 0.06f;
            float ox = c->x + fx * hl, oz = c->z + fz * hl;
            glBegin(GL_TRIANGLES);
            glColor4f(1, 0.95f, 0.75f, 0.32f * nl);
            glVertex3f(ox + rx * 0.8f, y, oz + rz * 0.8f); glVertex3f(ox - rx * 0.8f, y, oz - rz * 0.8f);
            glColor4f(1, 0.95f, 0.75f, 0);
            glVertex3f(ox + fx * 16 - rx * 4.5f, y, oz + fz * 16 - rz * 4.5f);
            glColor4f(1, 0.95f, 0.75f, 0.32f * nl);
            glVertex3f(ox + rx * 0.8f, y, oz + rz * 0.8f);
            glColor4f(1, 0.95f, 0.75f, 0);
            glVertex3f(ox + fx * 16 - rx * 4.5f, y, oz + fz * 16 - rz * 4.5f);
            glVertex3f(ox + fx * 16 + rx * 4.5f, y, oz + fz * 16 + rz * 4.5f);
            glEnd();
            /* lanternas traseiras */
            lightPool(c->x - fx * (hl + 0.6f), y, c->z - fz * (hl + 0.6f), 1.8f, 1, 0.1f, 0.05f, 0.25f * nl);
            if (c->type == CAR_POLICE && P.wanted > 0) /* giroflex pinta o chao */
                lightPool(c->x, y, c->z, 7, ((int)(gtime * 6) & 1) ? 1 : 0.1f, 0.1f, ((int)(gtime * 6) & 1) ? 0.1f : 1, 0.3f * nl);
        }
        glDepthMask(GL_TRUE); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
    }

    /* marcadores de missao */
    glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    if (mState == 0) beam(mX, mZ, 1, 0.85f, 0.1f);
    else beam(dX, dZ, 0.1f, 1, 0.3f);
    glDepthMask(GL_TRUE);

    /* -------- HUD -------- */
    glDisable(GL_DEPTH_TEST); glDisable(GL_FOG);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); { float us = fminf(winW / 1280.0f, winH / 720.0f); if (us <= 0) us = 1; HW = winW / us; HH = winH / us; }
    glOrtho(0, HW, HH, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    char b[128];

    if (P.hurtT > 0) { glColor4f(0.8f, 0, 0, P.hurtT); rect(0, 0, HW, HH); }

    {   /* relogio */
        int hh = (int)clockH, mm = (int)((clockH - hh) * 60) / 10 * 10;
        snprintf(b, sizeof b, "%02d:%02d", hh, mm);
        text(20, 20, 3, b, 1, 1, 1);
        const char *per = dayL < 0.2f ? "NOITE" : clockH < 12 ? (dayL < 0.9f ? "AMANHECER" : "MANHA") : (dayL < 0.9f ? "ENTARDECER" : "TARDE");
        text(20 + textW(b, 3) + 12, 26, 2, per, 0.7f, 0.8f, 1);
    }
    snprintf(b, sizeof b, "$%08d", P.money);
    text(HW - textW(b, 4) - 24, 20, 4, b, 0.35f, 0.9f, 0.4f);
    glColor4f(0, 0, 0, 0.6f); rect(HW - 228, 60, 204, 16);
    glColor4f(0.85f, 0.15f, 0.15f, 1); rect(HW - 226, 62, 200 * fmaxf(0, P.hp) / 100, 12);
    if (B.dead || B.hp < 100) {                   /* vida do parceiro */
        float y = 150;
        glColor4f(0, 0, 0, 0.6f); rect(HW - 228, y, 204, 12);
        if (B.dead) {
            char t[24]; snprintf(t, sizeof t, "VOLTA EM %dS", (int)ceilf(fmaxf(0, B.deadT)));
            text(HW - 222, y - 1, 2, t, 1, 0.6f, 0.4f);
            text(HW - 228 - textW("PARCEIRO", 2) - 8, y - 1, 2, "PARCEIRO", 1, 0.7f, 0.3f);
        } else {
            int fl = B.hurtT > 0 && ((int)(gtime * 12) & 1);
            glColor4f(fl ? 1 : 0.95f, fl ? 1 : 0.5f, fl ? 1 : 0.1f, 1); rect(HW - 226, y + 2, 200 * B.hp / 100, 8);
            text(HW - 228 - textW("PARCEIRO", 2) - 8, y - 1, 2, "PARCEIRO", 1, 0.7f, 0.3f);
        }
    }
    if (P.inCar < 0 && (P.swim || P.stam < 100)) { /* folego */
        int warn = P.stam < 25 && ((int)(gtime * 5) & 1);
        glColor4f(0, 0, 0, 0.6f); rect(HW - 228, 128, 204, 12);
        glColor4f(warn ? 1 : 0.25f, warn ? 1 : 0.65f, 1, 1); rect(HW - 226, 130, 200 * P.stam / 100, 8);
        text(HW - 228 - textW("FOLEGO", 2) - 8, 127, 2, "FOLEGO", 0.6f, 0.85f, 1);
    }
    for (int i = 0; i < 5; i++) {
        float cx = HW - 40 - (4 - i) * 38, cy = 100;
        glColor4f(0, 0, 0, 0.7f); star(cx + 2, cy + 2, 16, 0);
        int lit = i < P.wanted;
        if (lit && P.wantedT > 6 && ((int)(gtime * 4) & 1)) lit = 0;
        if (lit) glColor4f(1, 0.85f, 0.1f, 1); else glColor4f(0.35f, 0.35f, 0.35f, 0.8f);
        star(cx, cy, 16, lit);
    }
    if (P.inCar >= 0) {
        Car *c = &cars[P.inCar];
        snprintf(b, sizeof b, "%3d KM/HH", (int)(fabsf(c->speed) * 3.6f));
        text(HW - textW(b, 4) - 24, HH - 60, 4, b, 1, 1, 1);
        glColor4f(0, 0, 0, 0.6f); rect(HW - 228, HH - 80, 204, 10);
        glColor4f(0.9f, 0.6f, 0.1f, 1); rect(HW - 226, HH - 78, 200 * fmaxf(0, c->hp) / c->maxHp, 6);
    }

    if (mState == 0) textC(18, 3, "MISSAO: PEGUE A ENCOMENDA (FEIXE AMARELO)", 1, 0.9f, 0.3f);
    else {
        snprintf(b, sizeof b, "ENTREGUE NO FEIXE VERDE  TEMPO: %d", (int)mTime);
        textC(18, 3, b, mTime < 10 && ((int)(gtime * 4) & 1) ? 1 : 0.4f, 1, 0.4f);
    }
    if (msgT > 0 && msg[0]) textC(HH * 0.32f, 4, msg, 1, 1, 1);
    if (P.inCar < 0 && !P.dead)   /* aviso perto de um jetski */
        for (int i = 0; i < MAXCARS; i++)
            if (cars[i].active && cars[i].model == M_JETSKI && cars[i].wreck <= 0 && dist2(cars[i].x, cars[i].z, P.x, P.z) < 5.5f) {
                textC(HH * 0.62f, 3, "E: PILOTAR JETSKI", 0.3f, 1, 1); break;
            }
    if (hintT > 0) {
        text(20, HH - 290, 2, "WASD: MOVER   MOUSE/SETAS: GIRAR   SHIFT: CORRER", 1, 1, 1);
        text(20, HH - 272, 2, "CLIQUE/ESPACO: ATIRAR   E: ENTRAR/SAIR DO CARRO", 1, 1, 1);
        text(20, HH - 254, 2, "NO CARRO ESPACO = FREIO DE MAO   TAB: MOUSE   ESC: SAIR", 1, 1, 1);
    }

    /* minimapa */
    float ext = DESERT_END + ROAD / 2, ms = 200, sc = ms / ext, mw = (SEA_LIM + 25 + ROAD / 2) * sc;
    float mx0 = 20, my0 = HH - ms - 20, off = ROAD / 2;
#define MX(x) (mx0 + ((x) + off) * sc)
#define MY(z) (my0 + ((z) + off) * sc)
    glColor4f(0.15f, 0.15f, 0.17f, 0.85f); rect(mx0 - 4, my0 - 4, mw + 8, ms + 8);
    glColor4f(0.86f, 0.68f, 0.42f, 1); rect(mx0, my0, mw, ms);                         /* deserto */
    glColor4f(0.93f, 0.85f, 0.6f, 1); rect(MX(EDGE), my0, (SHORE - EDGE) * sc, ms);     /* praia */
    glColor4f(0.1f, 0.45f, 0.65f, 1); rect(MX(SHORE), my0, mx0 + mw - MX(SHORE), ms); /* mar */
    glColor4f(0.35f, 0.35f, 0.38f, 1); rect(mx0, my0, (WORLD + ROAD) * sc, (WORLD + ROAD) * sc);
    rect(MX(HWY_X - DRW / 2), MY(EDGE), DRW * sc, (DESERT_END - 15 - EDGE) * sc);
    rect(mx0, MY(DROAD_Z - DRW / 2), MX(EDGE + 32) - mx0, DRW * sc);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            if (isPark[i][j]) glColor4f(0.25f, 0.55f, 0.25f, 1); else glColor4f(0.6f, 0.58f, 0.5f, 1);
            float x0 = i * CELL + ROAD / 2, z0 = j * CELL + ROAD / 2;
            rect(MX(x0), MY(z0), (CELL - ROAD) * sc, (CELL - ROAD) * sc);
        }
    for (int i = 0; i < MAXCARS; i++)
        if (cars[i].active && cars[i].type == CAR_POLICE && cars[i].wreck <= 0) {
            if ((int)(gtime * 6) & 1) glColor4f(1, 0.1f, 0.1f, 1); else glColor4f(0.2f, 0.3f, 1, 1);
            rect(MX(cars[i].x) - 3, MY(cars[i].z) - 3, 6, 6);
        }
    for (int j = 0; j < NJET; j++)   /* jetskis */
        if (jetIdx[j] >= 0 && cars[jetIdx[j]].active && cars[jetIdx[j]].model == M_JETSKI && jetIdx[j] != P.inCar) {
            glColor4f(0.2f, 1, 1, 1); rect(MX(cars[jetIdx[j]].x) - 2.5f, MY(cars[jetIdx[j]].z) - 2.5f, 5, 5);
        }
    if (P.x > SHORE - 20)
        for (int i = 0; i < NSHARK; i++)
            if (sharks[i].state != 3) {
                glColor4f(sharks[i].state == 1 ? 1 : 0.25f, 0.25f, 0.3f, 1);
                rect(MX(sharks[i].x) - 2.5f, MY(sharks[i].z) - 2.5f, 5, 5);
            }
    float ox = mState == 0 ? mX : dX, oz = mState == 0 ? mZ : dZ;
    if (mState == 0) glColor4f(1, 0.85f, 0.1f, 1); else glColor4f(0.1f, 1, 0.3f, 1);
    rect(MX(ox) - 5, MY(oz) - 5, 10, 10);
    {
        float px = MX(P.x), py = MY(P.z), s = sinf(P.a), c = cosf(P.a);
        glColor4f(1, 1, 1, 1);
        glBegin(GL_TRIANGLES);
        glVertex2f(px + s * 8, py + c * 8);
        glVertex2f(px - s * 4 + c * 5, py - c * 4 - s * 5);
        glVertex2f(px - s * 4 - c * 5, py - c * 4 + s * 5);
        glEnd();
    }
#undef MX
#undef MY

    if (P.dead) {
        float t = 1 - P.deadT / 4;
        glColor4f(P.dead == 1 ? 0.4f : 0.1f, 0.05f, P.dead == 1 ? 0.05f : 0.3f, fminf(0.6f, t * 1.5f)); rect(0, 0, HW, HH);
        textC(HH * 0.42f, 10, P.dead == 1 ? "VOCE MORREU" : "PRESO!", P.dead == 1 ? 0.9f : 0.4f, P.dead == 1 ? 0.15f : 0.6f, P.dead == 1 ? 0.15f : 1);
    } else if (P.bustT > 0.5f) {
        textC(HH * 0.42f, 4, "A POLICIA ESTA TE PRENDENDO! FUJA!", 0.6f, 0.7f, 1);
    }
    glDisable(GL_BLEND);
}

/* ------------------------------------------------------------- garagem */
static void statBar(float x, float y, const char *label, float v) {
    text(x, y, 2, label, 0.85f, 0.85f, 0.9f);
    glColor4f(0, 0, 0, 0.6f); rect(x + 170, y - 2, 224, 18);
    glColor4f(0.25f, 0.25f, 0.28f, 1); rect(x + 172, y, 220, 14);
    glColor4f(0.95f, 0.65f, 0.1f, 1); rect(x + 172, y, 220 * clampf(v, 0.04f, 1), 14);
}

static void renderGarage(void) {
    glViewport(0, 0, winW, winH);
    glClearColor(0.08f, 0.08f, 0.1f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(45, (double)winW / winH, 0.3, 200);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    {   /* enquadra o carro conforme o formato da janela (painel fica a direita/em cima) */
        float asp = (float)winW / (winH > 0 ? winH : 1), wide = asp > 1.3f;
        float d = 10.5f * fmaxf(1, 1.6f / asp), ox = wide ? 3.2f : 0, ty = wide ? 1.0f : 1.0f + d * 0.12f;
        gluLookAt(ox, 3.4f + (wide ? 0 : d * 0.1f), d, ox, ty, 0, 0, 1, 0);
    }
    float lp[4] = {0.3f, 1.0f, 0.6f, 0};
    glLightfv(GL_LIGHT0, GL_POSITION, lp);
    glEnable(GL_LIGHTING); glEnable(GL_DEPTH_TEST); glDisable(GL_FOG);

    /* sala: chao, paredes, portao */
    glColor3f(0.32f, 0.32f, 0.34f); box(-14, -0.1f, -10, 14, 0, 12);
    glColor3f(0.55f, 0.5f, 0.42f);  box(-14, 0, -10, 14, 9, -9.6f);
    box(-14, 0, -10, -13.6f, 9, 12); box(13.6f, 0, -10, 14, 9, 12);
    glColor3f(0.45f, 0.45f, 0.5f);
    for (int i = 0; i < 9; i++) box(-6, 0.3f + i * 0.75f, -9.6f, 6, 0.9f + i * 0.75f, -9.5f); /* portao de enrolar */
    glColor3f(0.75f, 0.6f, 0.1f); box(-6.3f, 0, -9.6f, -6, 7.2f, -9.4f); box(6, 0, -9.6f, 6.3f, 7.2f, -9.4f);
    /* ferramentas na parede */
    glColor3f(0.6f, 0.12f, 0.1f); box(-12.5f, 0, -9.5f, -9.5f, 2.2f, -8.2f);
    glColor3f(0.2f, 0.2f, 0.22f); for (int i = 0; i < 3; i++) box(-12.4f, 0.4f + i * 0.65f, -8.19f, -9.6f, 0.8f + i * 0.65f, -8.15f);
    glColor3f(0.15f, 0.15f, 0.17f); for (int i = 0; i < 3; i++) cbox(10.5f, 0.45f + i * 0.45f, -8.2f, 1.4f, 0.45f, 1.4f); /* pneus */

    /* plataforma giratoria */
    float ang = gtime * 0.6f;
    glPushMatrix(); glRotatef(ang * 57.29578f, 0, 1, 0);
    glColor3f(0.2f, 0.2f, 0.23f);
    glBegin(GL_TRIANGLE_FAN); glNormal3f(0, 1, 0); glVertex3f(0, 0.06f, 0);
    for (int i = 0; i <= 40; i++) { float t = i * 2 * PI / 40; glVertex3f(cosf(t) * 4.2f, 0.06f, sinf(t) * 4.2f); }
    glEnd();
    glColor3f(0.9f, 0.7f, 0.1f);
    for (int i = 0; i < 12; i++) { float t = i * 2 * PI / 12; cbox(cosf(t) * 4.0f, 0.07f, sinf(t) * 4.0f, 0.3f, 0.03f, 0.3f); }
    glPopMatrix();

    Car g; memset(&g, 0, sizeof g);
    g.active = 1; g.type = CAR_CIVIL; g.model = gModel; g.x = 0; g.z = 0; g.a = ang;
    if (gColor == RAINBOW) { g.rainbow = 1; g.r = 1; g.g = 0.3f; g.b = 0.6f; }
    else { g.r = CARCOL[gColor][0]; g.g = CARCOL[gColor][1]; g.b = CARCOL[gColor][2]; }
    glPushMatrix(); glTranslatef(0, 0.06f, 0); drawCar(&g); glPopMatrix();

    /* luz do teto */
    glDisable(GL_LIGHTING); glEnable(GL_BLEND); glDepthMask(GL_FALSE);
    glColor4f(1, 0.95f, 0.7f, 0.08f);
    glBegin(GL_TRIANGLE_FAN); glVertex3f(0, 9, 0);
    for (int i = 0; i <= 30; i++) { float t = i * 2 * PI / 30; glVertex3f(cosf(t) * 4.5f, 0.05f, sinf(t) * 4.5f); }
    glEnd();
    glDepthMask(GL_TRUE);

    /* HUD */
    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); { float us = fminf(winW / 1280.0f, winH / 720.0f); if (us <= 0) us = 1; HW = winW / us; HH = winH / us; }
    glOrtho(0, HW, HH, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    const CarModel *m = &MODELS[gModel];
    char b[96];
    glColor4f(0, 0, 0, 0.55f); rect(0, 0, HW, 70);
    textC(16, 6, "GARAGEM", 1, 0.8f, 0.15f);

    float px = HW - 470, py = 120;
    glColor4f(0, 0, 0, 0.6f); rect(px - 20, py - 20, 450, 330);
    snprintf(b, sizeof b, "< %s >", m->name);
    text(px, py, 5, b, 1, 1, 1);
    text(px, py + 50, 2, m->desc, 0.7f, 0.85f, 1);
    statBar(px, py + 100, "VELOCIDADE", (m->top - 30) / 35);
    statBar(px, py + 135, "ACELERACAO", (m->acc - 15) / 30);
    statBar(px, py + 170, "CONTROLE", (m->turn - 1.4f) / 1.2f);
    statBar(px, py + 205, "RESISTENCIA", m->hp / 180);
    text(px, py + 250, 2, "COR:", 0.85f, 0.85f, 0.9f);
    for (int i = 0; i < NGCOLORS; i++) {
        float cx = px + 60 + i * 32;
        if (i == gColor) { glColor4f(1, 1, 1, 1); rect(cx - 3, py + 243, 30, 30); }
        if (i == RAINBOW) {                              /* quadradinho listrado */
            for (int s = 0; s < 6; s++) {
                float rr, gg, bb; hue2rgb(s / 6.0f + gtime * 0.25f, &rr, &gg, &bb);
                glColor4f(rr, gg, bb, 1); rect(cx, py + 246 + s * 4, 24, 4);
            }
        } else { glColor4f(CARCOL[i][0], CARCOL[i][1], CARCOL[i][2], 1); rect(cx, py + 246, 24, 24); }
    }
    if (gColor == RAINBOW) text(px + 60, py + 280, 2, "ARCO-IRIS!", 1, 0.85f, 0.3f);
    snprintf(b, sizeof b, "%d / %d", gModel + 1, NGARAGE);
    text(px + 410 - textW(b, 2), py + 288, 2, b, 0.6f, 0.6f, 0.6f);

    glColor4f(0, 0, 0, 0.55f); rect(0, HH - 60, HW, 60);
    textC(HH - 40, 2.5f, "A/D OU SETAS: TROCAR CARRO    W/S: COR    ENTER/ESPACO: SAIR DA GARAGEM", 1, 1, 1);
    glDisable(GL_BLEND);
}

/* ------------------------------------------------------------- abertura */
/* mascote original de blocos: bone vermelho, oculos escuros, jaqueta laranja
 * walk = fase da caminhada, amp = intensidade (0 parado)
 * waving: 0 normal, 1 braco direito acenando, 2 nadando (bracos em crawl, pernas batendo) */
static void drawMascot(float wave, float bob, float walk, float amp, int waving) {
    float sw = waving == 2 ? sinf(walk * 3) * 18 : sinf(walk) * 40 * amp;
    glPushMatrix(); glTranslatef(0, bob, 0);
    for (int s = -1; s <= 1; s += 2) {                       /* pernas (pivo no quadril) */
        float x0 = s > 0 ? 0 : -0.5f, x1 = s > 0 ? 0.5f : 0;
        glPushMatrix(); glTranslatef(0, 1.5f, 0); glRotatef(sw * s, 1, 0, 0); glTranslatef(0, -1.5f, 0);
        glColor3f(0.15f, 0.32f, 0.2f); box(x0, 0.25f, -0.25f, x1, 1.5f, 0.25f);
        glColor3f(0.95f, 0.95f, 0.95f); box(x0 + 0.02f * s, 0, -0.3f, x1 + 0.02f * s, 0.25f, 0.32f); /* tenis */
        glPopMatrix();
    }
    glColor3f(0.95f, 0.5f, 0.1f); box(-0.5f, 1.5f, -0.25f, 0.5f, 3.0f, 0.25f);   /* jaqueta */
    glColor3f(0.98f, 0.98f, 0.95f); box(-0.18f, 1.6f, 0.25f, 0.18f, 2.95f, 0.27f); /* camiseta */
    glColor3f(0.2f, 0.2f, 0.2f); box(-0.5f, 1.45f, -0.26f, 0.5f, 1.6f, 0.26f);   /* cinto */
    for (int s = -1; s <= 1; s += 2) {                       /* bracos (pivo no ombro) */
        glPushMatrix(); glTranslatef(0.75f * s, 2.85f, 0);
        if (waving == 2) glRotatef(amp > 0.2f ? walk * 57.3f * 1.6f + (s > 0 ? 180 : 0) : sinf(wave * 0.3f + s) * 40, 1, 0, 0);
        else if (s > 0 && waving) glRotatef(150 + 25 * sinf(wave), 0, 0, 1);
        else glRotatef(-sw * s, 1, 0, 0);
        glColor3f(0.95f, 0.5f, 0.1f); box(-0.25f, -1.1f, -0.25f, 0.25f, 0.15f, 0.25f);
        glColor3f(0.85f, 0.62f, 0.45f); box(-0.25f, -1.5f, -0.25f, 0.25f, -1.1f, 0.25f);
        glPopMatrix();
    }
    /* cabeca */
    glColor3f(0.85f, 0.62f, 0.45f); box(-0.5f, 3.0f, -0.5f, 0.5f, 4.0f, 0.5f);
    glColor3f(0.05f, 0.05f, 0.08f); box(-0.42f, 3.5f, 0.5f, 0.42f, 3.68f, 0.53f);  /* oculos */
    glColor3f(0.6f, 0.3f, 0.25f); box(-0.2f, 3.2f, 0.5f, 0.2f, 3.27f, 0.52f);      /* boca */
    glColor3f(0.85f, 0.1f, 0.1f); box(-0.53f, 3.85f, -0.53f, 0.53f, 4.15f, 0.53f); /* bone */
    box(-0.45f, 3.85f, 0.5f, 0.45f, 3.95f, 0.95f);                                 /* aba */
    glPopMatrix();
}

static void renderIntro(float dt) {
    float t = introT;
    glViewport(0, 0, winW, winH);
    glClearColor(0.45f, 0.7f, 0.95f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(45, (double)winW / winH, 0.3, 200);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    float asp = (float)winW / (winH > 0 ? winH : 1), d = 9 * fmaxf(1, 1.3f / asp);
    gluLookAt(0, 2.6f, d, 0, 2.0f, 0, 0, 1, 0);
    float lp[4] = {0.4f, 0.8f, 0.7f, 0};
    glLightfv(GL_LIGHT0, GL_POSITION, lp);
    glEnable(GL_LIGHTING); glEnable(GL_DEPTH_TEST); glDisable(GL_FOG);
    /* chao de blocos de grama */
    for (int i = -22; i <= 22; i++)
        for (int j = -25; j <= 8; j++) {
            float v = ((i * 7 + j * 13) & 3) * 0.03f;
            glColor3f(0.3f + v, 0.62f + v, 0.25f); box(i - 0.5f, -1, j - 0.5f, i + 0.5f, 0, j + 0.5f);
            glColor3f(0.5f, 0.35f, 0.2f); box(i - 0.5f, -1, j + 0.45f, i + 0.5f, -0.15f, j + 0.51f);
        }
    /* aparece (cresce com quique), acena, some no poof */
    float sc = 1;
    if (t < 0.6f) { float u = t / 0.6f; sc = u * (1 + 0.35f * sinf(u * PI)); }
    if (t > 3.6f) sc = fmaxf(0, 1 - (t - 3.6f) / 0.25f);
    if (t > 3.6f && !introPoof) {
        introPoof = 1;
        for (int i = 0; i < 90; i++) particle(frand(-1, 1), frand(0.5f, 4), frand(-0.5f, 0.5f), 4, 6, 0.95f, 0.95f, 0.95f, frand(0.6f, 1.2f), frand(0.25f, 0.5f));
    }
    updateParts(dt);
    if (sc > 0.01f) {
        glPushMatrix(); glScalef(sc, sc, sc); glRotatef(15 * sinf(t * 0.8f), 0, 1, 0);
        drawMascot(t * 7, fabsf(sinf(t * 3.5f)) * 0.12f, 0, 0, 1);
        glPopMatrix();
    }
    glDisable(GL_LIGHTING);
    for (int i = 0; i < MAXPART; i++)
        if (parts[i].active) {
            Part *p = &parts[i];
            glColor3f(p->r, p->g, p->b); cbox(p->x, p->y, p->z, p->size, p->size, p->size);
        }
    /* texto */
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); { float us = fminf(winW / 1280.0f, winH / 720.0f); if (us <= 0) us = 1; HW = winW / us; HH = winH / us; }
    glOrtho(0, HW, HH, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    if (t > 0.4f && t < 3.7f) textC(HH * 0.12f, 4, "E AI! BEM-VINDO A CIDADE LIVRE!", 1, 1, 1);
    if (t > 3.9f) textC(HH * 0.12f, 4, "BOA SORTE!", 1, 0.85f, 0.2f);
    textC(HH - 40, 2, "QUALQUER TECLA: PULAR", 0.9f, 0.9f, 0.95f);
    if (t > INTRO_LEN - 0.5f) { glColor4f(0, 0, 0, (t - (INTRO_LEN - 0.5f)) / 0.5f); rect(0, 0, HW, HH); } /* fade */
    glDisable(GL_BLEND);
}

static void endIntro(void) {
    introT = INTRO_LEN;
    for (int i = 0; i < MAXPART; i++) parts[i].active = 0;
}

static void garageKey(SDL_Scancode sc) {
    if (sc == SDL_SCANCODE_A || sc == SDL_SCANCODE_LEFT) gModel = (gModel + NGARAGE - 1) % NGARAGE;
    else if (sc == SDL_SCANCODE_D || sc == SDL_SCANCODE_RIGHT) gModel = (gModel + 1) % NGARAGE;
    else if (sc == SDL_SCANCODE_W || sc == SDL_SCANCODE_UP) gColor = (gColor + NGCOLORS - 1) % NGCOLORS;
    else if (sc == SDL_SCANCODE_S || sc == SDL_SCANCODE_DOWN) gColor = (gColor + 1) % NGCOLORS;
    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) leaveGarage();
}

static void initGL(void) {
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_NORMALIZE);
    glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    float amb[4] = {0.45f, 0.45f, 0.5f, 1}, dif[4] = {0.75f, 0.72f, 0.65f, 1};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    glShadeModel(GL_SMOOTH);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float fc[4] = {0.55f, 0.75f, 0.95f, 1};
    glFogi(GL_FOG_MODE, GL_LINEAR); glFogfv(GL_FOG_COLOR, fc);
    glFogf(GL_FOG_START, 140); glFogf(GL_FOG_END, 420);
    glLineWidth(2);
    glEnable(GL_MULTISAMPLE);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    srand((unsigned)time(NULL));
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    SDL_Window *win = SDL_CreateWindow("Cidade Livre", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, flags);
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
    if (!ctx) { /* tenta sem antialiasing */
        if (win) SDL_DestroyWindow(win);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        win = SDL_CreateWindow("Cidade Livre", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, flags);
        ctx = win ? SDL_GL_CreateContext(win) : NULL;
        if (!ctx) { fprintf(stderr, "OpenGL: %s\n", SDL_GetError()); return 1; }
    }
    SDL_GL_SetSwapInterval(1);
    SDL_SetRelativeMouseMode(SDL_TRUE);

    initGL();
    genCity();
    buildCityList();
    buildNightList();
    initGame();
    camX = P.x - 7; camZ = P.z - 7;

    Uint64 last = SDL_GetPerformanceCounter();
    int running = 1;
    while (running) {
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)(now - last) / (float)SDL_GetPerformanceFrequency();
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        float mdx = 0;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Scancode sc = e.key.keysym.scancode;
                if (sc == SDL_SCANCODE_ESCAPE) running = 0;
                else if (inGarage && introT < INTRO_LEN) endIntro();
                else if (inGarage) garageKey(sc);
                else if (sc == SDL_SCANCODE_E || sc == SDL_SCANCODE_F) toggleCar();
                else if (sc == SDL_SCANCODE_TAB) SDL_SetRelativeMouseMode(!SDL_GetRelativeMouseMode());
            } else if (e.type == SDL_MOUSEMOTION && SDL_GetRelativeMouseMode()) mdx += e.motion.xrel;
        }
        SDL_GL_GetDrawableSize(win, &winW, &winH);
        const Uint8 *k = SDL_GetKeyboardState(NULL);
        int fire = ((SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(1)) && SDL_GetRelativeMouseMode()) ||
                   (k[SDL_SCANCODE_SPACE] && P.inCar < 0);

        gtime += dt;
        if (inGarage && introT < INTRO_LEN) {
            introT += dt;
            renderIntro(dt);
            if (introT >= INTRO_LEN) endIntro();
            SDL_GL_SwapWindow(win);
            continue;
        }
        if (inGarage) {
            renderGarage();
            SDL_GL_SwapWindow(win);
            continue;
        }
        if (msgT > 0) msgT -= dt;
        if (hintT > 0) hintT -= dt;
        clockH += dt / HOUR_SECS;
        if (clockH >= 24) clockH -= 24;
        updatePlayer(dt, k, mdx, fire);
        updateCars(dt);
        updatePeds(dt);
        updateSharks(dt);
        updateBuddy(dt);
        updateBullets(dt);
        updateParts(dt);
        updateCamera(dt);
        render();
        SDL_GL_SwapWindow(win);
    }
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
