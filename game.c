#include "raylib.h"
#include <math.h>

#define SCREEN_W 1280
#define SCREEN_H 720
#define MAX_BULLETS 30
#define MAX_ENEMY_BULLETS 40
#define MAX_ASTEROIDS 10
#define ASTEROID_POINTS 8   // corners in each asteroid shape

#define ENEMY_ROWS 5        // most rows a wave can have
#define ENEMY_COLS 10
#define ENEMY_GAP_X 70      // distance between enemies, left-right
#define ENEMY_GAP_Y 50      // distance between rows, up-down

#define BOSS_WAVE 3         // the last wave is the boss fight

// Game states (which screen we are on)
#define STATE_START     0
#define STATE_PLAYING   1
#define STATE_GAME_OVER 2
#define STATE_WIN       3

// The player's ship
typedef struct {
    float x;
    float y;
    float speed;
} Ship;

// One bullet (used for player bullets, enemy bullets and boss bullets)
typedef struct {
    float x;
    float y;
    float dx;      // sideways movement per frame (0 = straight, used by boss spread shots)
    float speed;   // up or down movement per frame
    bool active;
} Bullet;

// One enemy in the grid
typedef struct {
    float x;      // center of the enemy
    float y;
    bool alive;   // true = still in the grid, false = destroyed
} Enemy;

// One falling asteroid
typedef struct {
    float x;                        // center
    float y;
    float dx;                       // sideways drift per frame
    float speed;                    // falling speed per frame
    float radius;                   // size
    float rotation;                 // current angle (radians)
    float spin;                     // how much it rotates per frame
    float shape[ASTEROID_POINTS];   // distance of each corner from center (0.7 to 1.0 of radius)
    bool active;
} Asteroid;

// The boss (wave 3)
typedef struct {
    float x;        // center
    float y;
    float speed;    // sideways speed per frame
    int dir;        // 1 = moving right, -1 = moving left
    int health;
    int maxHealth;
} Boss;

int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "Asteroid Invaders");
    SetTargetFPS(60);

    // ---------- WAVE DIFFICULTY TABLE ----------
    // index 0 = wave 1, index 1 = wave 2, index 2 = boss wave
    int   waveRows[3]         = { 4,     5,     0     };   // rows of enemies (boss wave has none)
    float waveGridSpeed[3]    = { 2.5f,  4.5f,  0.0f  };   // grid sideways speed
    int   waveFireMin[3]      = { 30,    10,    70    };   // gap between enemy/boss shots, shortest (frames)
    int   waveFireMax[3]      = { 70,    35,    110   };   // gap between enemy/boss shots, longest (frames)
    float waveBulletSpeed[3]  = { 5.0f,  7.0f,  6.0f  };   // enemy/boss bullet speed
    int   waveRockMin[3]      = { 80,    40,    60    };   // gap between asteroids, shortest (frames)
    int   waveRockMax[3]      = { 150,   80,    120   };   // gap between asteroids, longest (frames)

    // ---------- GAME VARIABLES ----------
    // (their starting values are set when a new game starts, see "START A NEW GAME")
    Ship ship;
    Bullet bullets[MAX_BULLETS];
    Bullet enemyBullets[MAX_ENEMY_BULLETS];
    Asteroid asteroids[MAX_ASTEROIDS];
    Enemy enemies[ENEMY_ROWS][ENEMY_COLS];
    Boss boss;

    int shootTimer = 0;
    int enemyShootTimer = 0;
    int asteroidTimer = 0;
    int bossShootTimer = 0;
    int bossHitTimer = 0;        // frames the boss flashes white after a hit

    float startX = (SCREEN_W - (ENEMY_COLS - 1) * ENEMY_GAP_X) / 2.0f;   // centers the grid
    float startY = 80;
    float gridSpeed = 1.0f;
    int gridDir = 1;

    Color rowColors[ENEMY_ROWS] = { PURPLE, RED, ORANGE, GOLD, LIME };

    int score = 0;
    int aliveCount = 0;
    int lives = 3;
    int invincibleTimer = 0;

    int wave = 1;                // current wave (1, 2, then 3 = boss)
    bool needWaveSetup = false;  // true = set up the current wave
    int waveTimer = 0;           // frames left in the "WAVE CLEAR" break (0 = not in a break)
    int introTimer = 0;          // frames left to show the wave banner

    int state = STATE_START;     // the game begins on the menu
    int frameCounter = 0;        // counts every frame, used for blinking and boss bobbing

    while (!WindowShouldClose())
    {
        frameCounter++;

        // ================= UPDATE =================

        // ---------- WIN or GAME OVER SCREEN: ENTER goes back to the menu ----------
        if (state == STATE_GAME_OVER || state == STATE_WIN) {
            if (IsKeyPressed(KEY_ENTER)) state = STATE_START;
        }

        // ---------- MENU: ENTER starts a new game ----------
        else if (state == STATE_START) {

            if (IsKeyPressed(KEY_ENTER)) {

                // ---------- START A NEW GAME (reset everything) ----------
                ship.x = SCREEN_W / 2;
                ship.y = SCREEN_H - 50;
                ship.speed = 5;

                for (int i = 0; i < MAX_BULLETS; i++) {
                    bullets[i].active = false;
                    bullets[i].speed = 10;
                    bullets[i].dx = 0;
                }
                for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
                    enemyBullets[i].active = false;
                    enemyBullets[i].speed = 5;
                    enemyBullets[i].dx = 0;
                }
                for (int i = 0; i < MAX_ASTEROIDS; i++) {
                    asteroids[i].active = false;
                }
                for (int r = 0; r < ENEMY_ROWS; r++) {
                    for (int c = 0; c < ENEMY_COLS; c++) {
                        enemies[r][c].alive = false;   // real setup happens in "SET UP A NEW WAVE"
                    }
                }
                boss.health = 0;

                shootTimer = 0;
                score = 0;
                aliveCount = 0;
                lives = 3;
                invincibleTimer = 0;

                wave = 1;
                needWaveSetup = true;
                waveTimer = 0;
                introTimer = 0;

                state = STATE_PLAYING;
            }
        }

        // ---------- PLAYING ----------
        else if (state == STATE_PLAYING) {

            int w = wave - 1;   // index into the difficulty table (wave 1 -> 0, wave 2 -> 1, boss -> 2)

            // ---------- SET UP A NEW WAVE ----------
            if (needWaveSetup) {

                if (wave < BOSS_WAVE) {
                    // normal wave: place the enemy grid
                    for (int r = 0; r < ENEMY_ROWS; r++) {
                        for (int c = 0; c < ENEMY_COLS; c++) {
                            enemies[r][c].x = startX + c * ENEMY_GAP_X;
                            enemies[r][c].y = startY + r * ENEMY_GAP_Y;
                            enemies[r][c].alive = (r < waveRows[w]);   // only use this wave's rows
                        }
                    }
                    aliveCount = waveRows[w] * ENEMY_COLS;
                    gridSpeed = waveGridSpeed[w];
                    gridDir = 1;
                    enemyShootTimer = 60;
                }
                else {
                    // boss wave: place the boss
                    boss.x = SCREEN_W / 2;
                    boss.y = 150;
                    boss.speed = 3;
                    boss.dir = 1;
                    boss.maxHealth = 50;
                    boss.health = 50;
                    bossShootTimer = 90;
                    bossHitTimer = 0;
                    aliveCount = 0;
                }

                asteroidTimer = 120;
                introTimer = 120;               // show the wave banner for 2 seconds
                needWaveSetup = false;
            }

            // Ship movement
            if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A))  ship.x -= ship.speed;
            if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) ship.x += ship.speed;
            if (ship.x < 20)            ship.x = 20;
            if (ship.x > SCREEN_W - 20) ship.x = SCREEN_W - 20;

            // Shooting
            if (shootTimer > 0) shootTimer--;
            if (IsKeyDown(KEY_SPACE) && shootTimer == 0) {
                for (int i = 0; i < MAX_BULLETS; i++) {
                    if (!bullets[i].active) {
                        bullets[i].active = true;
                        bullets[i].x = ship.x;
                        bullets[i].y = ship.y - 20;
                        shootTimer = 15;
                        break;
                    }
                }
            }

            // Move player bullets
            for (int i = 0; i < MAX_BULLETS; i++) {
                if (bullets[i].active) {
                    bullets[i].y -= bullets[i].speed;
                    if (bullets[i].y < 0) bullets[i].active = false;
                }
            }

            if (invincibleTimer > 0) invincibleTimer--;
            if (introTimer > 0) introTimer--;
            if (bossHitTimer > 0) bossHitTimer--;

            // ---------- BREAK BETWEEN WAVES ----------
            if (waveTimer > 0) {
                waveTimer--;
                if (waveTimer == 0) {
                    wave++;                 // go to the next wave
                    needWaveSetup = true;
                }
            }

            // ---------- WAVE IN PROGRESS ----------
            else {

                // Demo key: B skips the current wave (for testing and presentation)
                if (IsKeyPressed(KEY_B)) {
                    if (wave < BOSS_WAVE) {
                        for (int r = 0; r < ENEMY_ROWS; r++) {
                            for (int c = 0; c < ENEMY_COLS; c++) {
                                enemies[r][c].alive = false;
                            }
                        }
                        aliveCount = 0;
                    }
                    else {
                        boss.health = 0;
                    }
                }

                // ===== ENEMY GRID (waves 1 and 2) =====
                if (wave < BOSS_WAVE) {

                    // Move the enemy grid sideways
                    bool hitEdge = false;
                    for (int r = 0; r < ENEMY_ROWS; r++) {
                        for (int c = 0; c < ENEMY_COLS; c++) {
                            if (enemies[r][c].alive) {
                                enemies[r][c].x += gridSpeed * gridDir;
                                if (enemies[r][c].x < 25 || enemies[r][c].x > SCREEN_W - 25) {
                                    hitEdge = true;
                                }
                            }
                        }
                    }

                    // If any enemy touched an edge: reverse and step down
                    if (hitEdge) {
                        gridDir = -gridDir;
                        for (int r = 0; r < ENEMY_ROWS; r++) {
                            for (int c = 0; c < ENEMY_COLS; c++) {
                                enemies[r][c].y += 20;
                            }
                        }
                    }

                    // Enemies reached the ship's level: invasion, game over
                    for (int r = 0; r < ENEMY_ROWS; r++) {
                        for (int c = 0; c < ENEMY_COLS; c++) {
                            if (enemies[r][c].alive && enemies[r][c].y + 12 > ship.y - 20) {
                                lives = 0;
                            }
                        }
                    }

                    // Enemy shooting: the lowest alive enemy in a random column fires
                    if (enemyShootTimer > 0) {
                        enemyShootTimer--;
                    } else {
                        int c = GetRandomValue(0, ENEMY_COLS - 1);

                        for (int r = ENEMY_ROWS - 1; r >= 0; r--) {
                            if (enemies[r][c].alive) {
                                for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
                                    if (!enemyBullets[i].active) {
                                        enemyBullets[i].active = true;
                                        enemyBullets[i].x = enemies[r][c].x;
                                        enemyBullets[i].y = enemies[r][c].y + 12;
                                        enemyBullets[i].dx = 0;                     // straight down
                                        enemyBullets[i].speed = waveBulletSpeed[w];
                                        break;
                                    }
                                }
                                break;
                            }
                        }

                        enemyShootTimer = GetRandomValue(waveFireMin[w], waveFireMax[w]);
                    }

                    // Player bullet hits enemy
                    for (int i = 0; i < MAX_BULLETS; i++) {
                        if (bullets[i].active) {
                            Rectangle bulletBox = { bullets[i].x - 2, bullets[i].y - 10, 4, 12 };

                            for (int r = 0; r < ENEMY_ROWS; r++) {
                                for (int c = 0; c < ENEMY_COLS; c++) {
                                    if (enemies[r][c].alive && bullets[i].active) {
                                        Rectangle enemyBox = { enemies[r][c].x - 15, enemies[r][c].y - 13, 30, 25 };

                                        if (CheckCollisionRecs(bulletBox, enemyBox)) {
                                            enemies[r][c].alive = false;
                                            bullets[i].active = false;
                                            score += 10;
                                            aliveCount--;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== BOSS (wave 3) =====
                else {
                    bool angry = (boss.health <= boss.maxHealth / 2);   // below half health: angry phase

                    // Boss movement: left-right, bouncing at the edges, and gently bobbing up-down
                    float bossSpeed = boss.speed;
                    if (angry) bossSpeed = boss.speed * 1.7f;

                    boss.x += bossSpeed * boss.dir;
                    if (boss.x < 140)            { boss.x = 140;            boss.dir = 1;  }
                    if (boss.x > SCREEN_W - 140) { boss.x = SCREEN_W - 140; boss.dir = -1; }
                    boss.y = 150 + sinf(frameCounter * 0.03f) * 20;

                    // Boss shooting: a spread of 3 bullets (5 when angry)
                    if (bossShootTimer > 0) {
                        bossShootTimer--;
                    } else {
                        int count = 3;
                        if (angry) count = 5;

                        for (int s = 0; s < count; s++) {
                            for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
                                if (!enemyBullets[i].active) {
                                    enemyBullets[i].active = true;
                                    enemyBullets[i].x = boss.x;
                                    enemyBullets[i].y = boss.y + 40;
                                    enemyBullets[i].speed = waveBulletSpeed[w];
                                    // spread: for 3 bullets dx = -1.5, 0, 1.5
                                    enemyBullets[i].dx = (s - (count - 1) / 2.0f) * 1.5f;
                                    break;
                                }
                            }
                        }

                        bossShootTimer = GetRandomValue(waveFireMin[w], waveFireMax[w]);
                        if (angry) bossShootTimer = bossShootTimer / 2;   // shoots twice as often
                    }

                    // Player bullet hits boss
                    Rectangle bossBox = { boss.x - 120, boss.y - 45, 240, 80 };

                    for (int i = 0; i < MAX_BULLETS; i++) {
                        if (bullets[i].active && boss.health > 0) {
                            Rectangle bulletBox = { bullets[i].x - 2, bullets[i].y - 10, 4, 12 };

                            if (CheckCollisionRecs(bulletBox, bossBox)) {
                                bullets[i].active = false;
                                boss.health--;
                                score += 5;
                                bossHitTimer = 5;    // flash white for 5 frames
                            }
                        }
                    }
                }

                // ===== THINGS IN EVERY WAVE =====

                // Move enemy and boss bullets
                for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
                    if (enemyBullets[i].active) {
                        enemyBullets[i].y += enemyBullets[i].speed;
                        enemyBullets[i].x += enemyBullets[i].dx;
                        if (enemyBullets[i].y > SCREEN_H || enemyBullets[i].x < 0 || enemyBullets[i].x > SCREEN_W) {
                            enemyBullets[i].active = false;
                        }
                    }
                }

                // Spawn a new asteroid
                if (asteroidTimer > 0) {
                    asteroidTimer--;
                } else {
                    for (int i = 0; i < MAX_ASTEROIDS; i++) {
                        if (!asteroids[i].active) {
                            asteroids[i].active = true;
                            asteroids[i].x = GetRandomValue(50, SCREEN_W - 50);
                            asteroids[i].y = -40;
                            asteroids[i].radius = GetRandomValue(15, 35);
                            asteroids[i].speed = GetRandomValue(20, 40) / 10.0f;
                            asteroids[i].dx = GetRandomValue(-10, 10) / 10.0f;
                            asteroids[i].rotation = 0;
                            asteroids[i].spin = GetRandomValue(-20, 20) / 1000.0f;

                            for (int k = 0; k < ASTEROID_POINTS; k++) {
                                asteroids[i].shape[k] = GetRandomValue(70, 100) / 100.0f;
                            }
                            break;
                        }
                    }
                    asteroidTimer = GetRandomValue(waveRockMin[w], waveRockMax[w]);
                }

                // Move asteroids
                for (int i = 0; i < MAX_ASTEROIDS; i++) {
                    if (asteroids[i].active) {
                        asteroids[i].y += asteroids[i].speed;
                        asteroids[i].x += asteroids[i].dx;
                        asteroids[i].rotation += asteroids[i].spin;

                        if (asteroids[i].y > SCREEN_H + 50 || asteroids[i].x < -50 || asteroids[i].x > SCREEN_W + 50) {
                            asteroids[i].active = false;
                        }
                    }
                }

                // Player bullet hits asteroid
                for (int i = 0; i < MAX_BULLETS; i++) {
                    if (bullets[i].active) {
                        Rectangle bulletBox = { bullets[i].x - 2, bullets[i].y - 10, 4, 12 };

                        for (int a = 0; a < MAX_ASTEROIDS; a++) {
                            if (asteroids[a].active && bullets[i].active) {
                                Vector2 center = { asteroids[a].x, asteroids[a].y };

                                if (CheckCollisionCircleRec(center, asteroids[a].radius, bulletBox)) {
                                    asteroids[a].active = false;
                                    bullets[i].active = false;
                                    score += 20;
                                }
                            }
                        }
                    }
                }

                // Ship gets hit (enemy/boss bullet or asteroid)
                Rectangle shipBox = { ship.x - 18, ship.y - 18, 36, 33 };

                // by an enemy or boss bullet
                if (invincibleTimer == 0) {
                    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
                        if (enemyBullets[i].active) {
                            Rectangle eBulletBox = { enemyBullets[i].x - 3, enemyBullets[i].y - 6, 6, 12 };

                            if (CheckCollisionRecs(eBulletBox, shipBox)) {
                                enemyBullets[i].active = false;
                                lives--;
                                invincibleTimer = 120;
                                break;
                            }
                        }
                    }
                }

                // by an asteroid
                if (invincibleTimer == 0) {
                    for (int a = 0; a < MAX_ASTEROIDS; a++) {
                        if (asteroids[a].active) {
                            Vector2 center = { asteroids[a].x, asteroids[a].y };

                            if (CheckCollisionCircleRec(center, asteroids[a].radius * 0.8f, shipBox)) {
                                asteroids[a].active = false;
                                lives--;
                                invincibleTimer = 120;
                                break;
                            }
                        }
                    }
                }

                // ---------- END OF WAVE CHECKS ----------
                if (lives <= 0) {
                    state = STATE_GAME_OVER;                         // lost
                }
                else if (wave < BOSS_WAVE && aliveCount == 0) {
                    waveTimer = 180;                                 // 3-second break before the next wave

                    // clear the screen of danger during the break
                    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) enemyBullets[i].active = false;
                    for (int i = 0; i < MAX_ASTEROIDS; i++)     asteroids[i].active = false;
                }
                else if (wave == BOSS_WAVE && boss.health <= 0) {
                    score += 500;                                    // boss defeated bonus
                    state = STATE_WIN;                               // won
                }
            }
        }

        // ================= DRAW =================
        BeginDrawing();
        ClearBackground(BLACK);

        // ---------- MENU ----------
        if (state == STATE_START) {

            DrawText("ASTEROID INVADERS", (SCREEN_W - MeasureText("ASTEROID INVADERS", 70)) / 2, 110, 70, SKYBLUE);
            DrawText("Destroy the invaders. Dodge the asteroids. Defeat the boss.",
                     (SCREEN_W - MeasureText("Destroy the invaders. Dodge the asteroids. Defeat the boss.", 24)) / 2, 200, 24, GRAY);

            // Example enemy row, for decoration
            for (int c = 0; c < 5; c++) {
                float x = SCREEN_W / 2 - 140 + c * 70;
                float y = 280;
                Color col = rowColors[c];
                DrawRectangle(x - 15, y - 6, 30, 12, col);
                DrawRectangle(x - 6, y - 13, 12, 7, col);
                DrawRectangle(x - 15, y + 6, 6, 6, col);
                DrawRectangle(x + 9, y + 6, 6, 6, col);
            }

            // Controls, goal and points
            DrawText("LEFT / RIGHT  or  A / D   :   Move",  SCREEN_W / 2 - 220, 350, 22, WHITE);
            DrawText("SPACE                     :   Shoot", SCREEN_W / 2 - 220, 385, 22, WHITE);
            DrawText("Clear 2 waves, then defeat the BOSS!", SCREEN_W / 2 - 220, 435, 22, RED);
            DrawText("Enemy = 10    Asteroid = 20    Boss hit = 5    Boss defeated = 500",
                     (SCREEN_W - MeasureText("Enemy = 10    Asteroid = 20    Boss hit = 5    Boss defeated = 500", 20)) / 2, 480, 20, GOLD);

            // Blinking "press enter" (shown for 30 frames, hidden for 30)
            if ((frameCounter / 30) % 2 == 0) {
                DrawText("Press ENTER to start", (SCREEN_W - MeasureText("Press ENTER to start", 32)) / 2, 580, 32, YELLOW);
            }
        }

        // ---------- GAME SCREEN (playing, or frozen behind win / game over) ----------
        else {

            // Asteroids
            for (int i = 0; i < MAX_ASTEROIDS; i++) {
                if (asteroids[i].active) {
                    for (int k = 0; k < ASTEROID_POINTS; k++) {
                        int next = (k + 1) % ASTEROID_POINTS;

                        float angle1 = asteroids[i].rotation + k * (2 * PI / ASTEROID_POINTS);
                        float angle2 = asteroids[i].rotation + next * (2 * PI / ASTEROID_POINTS);
                        float dist1 = asteroids[i].radius * asteroids[i].shape[k];
                        float dist2 = asteroids[i].radius * asteroids[i].shape[next];

                        Vector2 p1 = { asteroids[i].x + cosf(angle1) * dist1, asteroids[i].y + sinf(angle1) * dist1 };
                        Vector2 p2 = { asteroids[i].x + cosf(angle2) * dist2, asteroids[i].y + sinf(angle2) * dist2 };

                        DrawLineEx(p1, p2, 2, LIGHTGRAY);
                    }
                }
            }

            // Ship (blinks while invincible)
            if (invincibleTimer == 0 || (invincibleTimer / 10) % 2 == 0) {
                DrawTriangle(
                    (Vector2){ ship.x,      ship.y - 20 },
                    (Vector2){ ship.x - 20, ship.y + 15 },
                    (Vector2){ ship.x + 20, ship.y + 15 },
                    SKYBLUE);
            }

            // Player bullets
            for (int i = 0; i < MAX_BULLETS; i++) {
                if (bullets[i].active) {
                    DrawRectangle(bullets[i].x - 2, bullets[i].y - 10, 4, 12, YELLOW);
                }
            }

            // Enemy and boss bullets
            for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
                if (enemyBullets[i].active) {
                    DrawRectangle(enemyBullets[i].x - 3, enemyBullets[i].y - 6, 6, 12, MAGENTA);
                }
            }

            // Enemies
            for (int r = 0; r < ENEMY_ROWS; r++) {
                for (int c = 0; c < ENEMY_COLS; c++) {
                    if (enemies[r][c].alive) {
                        float x = enemies[r][c].x;
                        float y = enemies[r][c].y;
                        Color col = rowColors[r];

                        DrawRectangle(x - 15, y - 6, 30, 12, col);   // body
                        DrawRectangle(x - 6, y - 13, 12, 7, col);    // cockpit on top
                        DrawRectangle(x - 15, y + 6, 6, 6, col);     // left leg
                        DrawRectangle(x + 9, y + 6, 6, 6, col);      // right leg
                    }
                }
            }

            // Boss
            if (wave == BOSS_WAVE && boss.health > 0) {
                float bx = boss.x;
                float by = boss.y;

                // color: dark red normally, bright red when angry, white for a moment when hit
                Color bodyCol = MAROON;
                if (boss.health <= boss.maxHealth / 2) bodyCol = RED;
                if (bossHitTimer > 0) bodyCol = WHITE;

                // wings
                DrawTriangle((Vector2){ bx - 80, by - 15 }, (Vector2){ bx - 130, by + 25 }, (Vector2){ bx - 80, by + 15 }, bodyCol);
                DrawTriangle((Vector2){ bx + 80, by - 15 }, (Vector2){ bx + 80, by + 15 }, (Vector2){ bx + 130, by + 25 }, bodyCol);

                // dome and body
                DrawCircle(bx, by - 20, 28, bodyCol);
                DrawRectangle(bx - 80, by - 20, 160, 40, bodyCol);

                // eye
                DrawCircle(bx, by - 18, 12, YELLOW);
                DrawCircle(bx, by - 18, 5, BLACK);

                // lights along the body
                for (int i = 0; i < 6; i++) {
                    DrawCircle(bx - 60 + i * 24, by + 6, 4, GOLD);
                }

                // cannons
                DrawRectangle(bx - 50, by + 20, 10, 16, DARKGRAY);
                DrawRectangle(bx - 5,  by + 20, 10, 22, DARKGRAY);
                DrawRectangle(bx + 40, by + 20, 10, 16, DARKGRAY);

                // health bar
                float barW = 600;
                float fill = barW * boss.health / boss.maxHealth;
                DrawText("BOSS", SCREEN_W / 2 - barW / 2 - 70, 52, 22, RED);
                DrawRectangle(SCREEN_W / 2 - barW / 2, 55, barW, 16, DARKGRAY);
                DrawRectangle(SCREEN_W / 2 - barW / 2, 55, fill, 16, RED);
                DrawRectangleLines(SCREEN_W / 2 - barW / 2, 55, barW, 16, WHITE);
            }

            // ---------- HUD (top bar) ----------
            DrawRectangle(0, 0, SCREEN_W, 40, Fade(DARKGRAY, 0.4f));
            DrawLine(0, 40, SCREEN_W, 40, GRAY);

            DrawText(TextFormat("SCORE: %d", score), 15, 10, 22, WHITE);

            if (wave < BOSS_WAVE) {
                DrawText(TextFormat("WAVE: %d", wave), 250, 10, 22, GOLD);
                DrawText(TextFormat("ENEMIES: %d", aliveCount), 400, 12, 20, GRAY);
            } else {
                DrawText("WAVE: BOSS", 250, 10, 22, RED);
            }

            // Lives as small ship icons
            DrawText("LIVES:", SCREEN_W - 200, 10, 22, WHITE);
            for (int i = 0; i < lives; i++) {
                float lx = SCREEN_W - 105 + i * 30;
                DrawTriangle(
                    (Vector2){ lx,      10 },
                    (Vector2){ lx - 10, 30 },
                    (Vector2){ lx + 10, 30 },
                    SKYBLUE);
            }

            // ---------- WAVE MESSAGES ----------
            if (state == STATE_PLAYING) {

                // Banner at the start of a wave
                if (introTimer > 0) {
                    if (wave < BOSS_WAVE) {
                        DrawText(TextFormat("WAVE %d", wave),
                                 (SCREEN_W - MeasureText(TextFormat("WAVE %d", wave), 70)) / 2, SCREEN_H / 2 - 35, 70, GOLD);
                    } else {
                        DrawText("BOSS FIGHT!", (SCREEN_W - MeasureText("BOSS FIGHT!", 70)) / 2, SCREEN_H / 2 - 35, 70, RED);
                    }
                }

                // Break between waves
                if (waveTimer > 0) {
                    DrawText(TextFormat("WAVE %d CLEAR!", wave),
                             (SCREEN_W - MeasureText(TextFormat("WAVE %d CLEAR!", wave), 60)) / 2, SCREEN_H / 2 - 60, 60, GREEN);

                    if (wave == 1) {
                        DrawText("Get ready for WAVE 2", (SCREEN_W - MeasureText("Get ready for WAVE 2", 30)) / 2, SCREEN_H / 2 + 20, 30, WHITE);
                    }
                    else if ((frameCounter / 15) % 2 == 0) {
                        DrawText("WARNING: BOSS INCOMING", (SCREEN_W - MeasureText("WARNING: BOSS INCOMING", 36)) / 2, SCREEN_H / 2 + 20, 36, RED);
                    }
                }
            }

            // ---------- GAME OVER SCREEN (drawn on top of the frozen game) ----------
            if (state == STATE_GAME_OVER) {
                DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(BLACK, 0.7f));   // dark see-through layer

                DrawText("GAME OVER", (SCREEN_W - MeasureText("GAME OVER", 80)) / 2, 220, 80, RED);
                DrawText(TextFormat("Final score: %d", score),
                         (SCREEN_W - MeasureText(TextFormat("Final score: %d", score), 32)) / 2, 330, 32, WHITE);

                if (wave < BOSS_WAVE) {
                    DrawText(TextFormat("Reached wave: %d", wave),
                             (SCREEN_W - MeasureText(TextFormat("Reached wave: %d", wave), 24)) / 2, 375, 24, GOLD);
                } else {
                    DrawText("Reached the BOSS", (SCREEN_W - MeasureText("Reached the BOSS", 24)) / 2, 375, 24, GOLD);
                }

                if ((frameCounter / 30) % 2 == 0) {
                    DrawText("Press ENTER for menu", (SCREEN_W - MeasureText("Press ENTER for menu", 28)) / 2, 430, 28, YELLOW);
                }
                DrawText("Press ESC to quit", (SCREEN_W - MeasureText("Press ESC to quit", 22)) / 2, 480, 22, GRAY);
            }

            // ---------- WIN SCREEN (drawn on top of the frozen game) ----------
            if (state == STATE_WIN) {
                DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(BLACK, 0.7f));

                DrawText("YOU WIN!", (SCREEN_W - MeasureText("YOU WIN!", 80)) / 2, 200, 80, GREEN);
                DrawText("The boss is destroyed!", (SCREEN_W - MeasureText("The boss is destroyed!", 28)) / 2, 295, 28, WHITE);
                DrawText(TextFormat("Final score: %d", score),
                         (SCREEN_W - MeasureText(TextFormat("Final score: %d", score), 32)) / 2, 345, 32, WHITE);
                DrawText(TextFormat("Lives left: %d", lives),
                         (SCREEN_W - MeasureText(TextFormat("Lives left: %d", lives), 24)) / 2, 390, 24, SKYBLUE);

                if ((frameCounter / 30) % 2 == 0) {
                    DrawText("Press ENTER for menu", (SCREEN_W - MeasureText("Press ENTER for menu", 28)) / 2, 440, 28, YELLOW);
                }
                DrawText("Press ESC to quit", (SCREEN_W - MeasureText("Press ESC to quit", 22)) / 2, 490, 22, GRAY);
            }
        }

        EndDrawing();
    }

    CloseWindow();
    return 0;
}