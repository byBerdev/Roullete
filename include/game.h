#ifndef ROULLETE_GAME_H
#define ROULLETE_GAME_H

#include <stdbool.h>
#include <stdint.h>

#define TEAM_SIZE 11
#define PLAYER_COUNT (2 * TEAM_SIZE)
#define ZIDANE 10
#define FIELD_X 33.55f
#define FIELD_Z 51.65f
#define GOAL_X 3.66f
#define GOAL_Y 2.44f
#define BALL_RADIUS 0.21f
#define MATCH_LENGTH 180.0f
#define GAME_STEP (1.0f / 60.0f)

typedef struct { float x, z; } Vec2;
typedef struct { float x, y, z; } Vec3;

typedef enum {
    MOTION_IDLE, MOTION_JOG, MOTION_SPRINT, MOTION_PASS,
    MOTION_SHOT, MOTION_SPIN, MOTION_SCISSOR, MOTION_COUNT
} Motion;

typedef enum {
    KICKOFF, LIVE, GOAL_CELEBRATION, SIDELINE, GOAL_KICK, CORNER, FULL_TIME
} MatchPhase;

typedef enum {
    ACT_SHOT = 1u << 0, ACT_PASS = 1u << 1, ACT_THROUGH = 1u << 2,
    ACT_SPIN = 1u << 3, ACT_TACKLE = 1u << 4, ACT_RUN = 1u << 5
} Action;

typedef enum {
    CUE_KICK = 1u << 0, CUE_POST = 1u << 1, CUE_GOAL = 1u << 2,
    CUE_WHISTLE = 1u << 3, CUE_STEAL = 1u << 4
} SoundCue;

typedef struct {
    Vec2 move;
    unsigned pressed;
    bool run;
} Controls;

typedef struct {
    Vec2 pos, home;
    float heading, speed, gait;
    Motion motion, skill;
    float skill_time, skill_length, cooldown;
    bool released;
    Vec2 kick_dir;
    float kick_speed, kick_lift;
} Player;

typedef struct {
    Vec3 pos, vel;
    int owner, last_touch;
    float pickup_delay, roll, roll_heading;
} Ball;

typedef struct {
    Player players[PLAYER_COUNT];
    Ball ball;
    MatchPhase phase;
    float remaining, phase_timer, time, owner_time;
    int score[2], scoring_team, restart_team, restart_actor;
    Vec2 restart_spot;
    unsigned cues;
    Action last_action;
    float last_action_time;
} Game;

static inline int team_of(int index) { return index / TEAM_SIZE; }
static inline bool is_keeper(int index) { return index % TEAM_SIZE == 0; }
static inline Vec2 flat(Vec3 p) { return (Vec2){p.x, p.z}; }

void game_reset(Game *game);
void game_step(Game *game, Controls input);
float player_motion_phase(const Player *player);

#endif
