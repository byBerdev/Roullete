#include "game.h"

#include <float.h>
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846f
#define TAU (2.0f * PI)

static float limit(float value, float lo, float hi)
{
    return fmaxf(lo, fminf(value, hi));
}

static Vec2 add(Vec2 a, Vec2 b) { return (Vec2){a.x + b.x, a.z + b.z}; }
static Vec2 sub(Vec2 a, Vec2 b) { return (Vec2){a.x - b.x, a.z - b.z}; }
static Vec2 scale(Vec2 a, float f) { return (Vec2){a.x * f, a.z * f}; }
static float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.z * b.z; }
static float dist2(Vec2 a, Vec2 b) { Vec2 d = sub(a, b); return dot(d, d); }

static Vec2 unit(Vec2 v)
{
    float size = sqrtf(dot(v, v));
    return size > 0.001f ? scale(v, 1.0f / size) : (Vec2){0, 0};
}

static Vec2 forward(const Player *p)
{
    return (Vec2){sinf(p->heading), cosf(p->heading)};
}

static float attack_side(int team) { return team == 0 ? 1.0f : -1.0f; }

static Vec2 bound_player(Vec2 p)
{
    return (Vec2){limit(p.x, -FIELD_X + 0.35f, FIELD_X - 0.35f),
                  limit(p.z, -FIELD_Z + 0.35f, FIELD_Z - 0.35f)};
}

static void turn_to(Player *p, Vec2 direction, float speed)
{
    if (dot(direction, direction) > 0.001f) {
        float wanted = atan2f(direction.x, direction.z);
        float delta = remainderf(wanted - p->heading, TAU);
        p->heading += limit(delta, -speed * GAME_STEP, speed * GAME_STEP);
    }
}

static void run_toward(Player *p, Vec2 target, float max_speed)
{
    Vec2 offset = sub(target, p->pos);
    float distance = sqrtf(dot(offset, offset));
    p->speed = 0;
    if (distance < 0.16f)
        return;
    Vec2 direction = scale(offset, 1.0f / distance);
    float step = fminf(max_speed * GAME_STEP, distance);
    p->pos = bound_player(add(p->pos, scale(direction, step)));
    p->speed = step / GAME_STEP;
    turn_to(p, direction, 16.0f);
}

static void reset_positions(Game *g, int team)
{
    static const Vec2 shape[TEAM_SIZE] = {
        {0, -48.1f},
        {-22, -32}, {-8, -34}, {8, -34}, {22, -32},
        {-25, -13}, {-9, -15}, {9, -15}, {25, -13},
        {7, -3.6f}, {-6, -5.5f}
    };
    for (int i = 0; i < PLAYER_COUNT; ++i) {
        int side = team_of(i);
        Vec2 home = scale(shape[i % TEAM_SIZE], attack_side(side));
        g->players[i] = (Player){.home = home, .pos = home,
                                .heading = side ? PI : 0.0f, .gait = (float)((13 * i) % 100) / 100.0f};
    }
    int receiver = team ? TEAM_SIZE + 9 : ZIDANE;
    g->players[receiver].pos = (Vec2){0, -0.72f * attack_side(team)};
    g->ball = (Ball){.pos = {0, BALL_RADIUS, 0}, .owner = -1, .last_touch = -1};
    g->restart_team = team;
    g->restart_actor = receiver;
    g->owner_time = 0.0f;
}

void game_reset(Game *g)
{
    memset(g, 0, sizeof(*g));
    reset_positions(g, 0);
    g->remaining = MATCH_LENGTH;
    g->phase_timer = 1.05f;
    g->phase = KICKOFF;
}

static void take_ball(Game *g, int index)
{
    g->ball.owner = index;
    g->ball.last_touch = index;
    g->ball.vel = (Vec3){0, 0, 0};
    g->owner_time = 0.0f;
}

static void strike(Game *g, int index, Vec2 direction, float speed, float lift)
{
    g->ball.owner = -1;
    g->ball.last_touch = index;
    g->ball.pickup_delay = 0.22f;
    g->ball.vel = (Vec3){speed * direction.x, lift, speed * direction.z};
    g->cues |= CUE_KICK;
}

static int nearest_player(const Game *g, int team, Vec2 point, bool allow_zidane)
{
    float best = FLT_MAX;
    int found = -1;
    for (int i = team * TEAM_SIZE + 1; i < (team + 1) * TEAM_SIZE; ++i) {
        if (i == ZIDANE && !allow_zidane)
            continue;
        float distance = dist2(g->players[i].pos, point);
        if (distance < best) {
            best = distance;
            found = i;
        }
    }
    return found;
}

static int pass_target(const Game *g, int from, Vec2 direction, bool through)
{
    int team = team_of(from);
    Vec2 origin = g->players[from].pos;
    float best = -FLT_MAX;
    int found = -1;
    for (int i = team * TEAM_SIZE + 1; i < (team + 1) * TEAM_SIZE; ++i) {
        if (i == from)
            continue;
        Vec2 delta = sub(g->players[i].pos, origin);
        float distance = sqrtf(dot(delta, delta));
        if (distance < 2.7f || distance > (through ? 35.0f : 25.0f))
            continue;
        float alignment = dot(direction, scale(delta, 1.0f / distance));
        if (alignment < 0.18f)
            continue;
        int rival = nearest_player(g, 1 - team, g->players[i].pos, true);
        float open = sqrtf(dist2(g->players[rival].pos, g->players[i].pos));
        float quality = 13.0f * alignment + 0.36f * fminf(open, 12.0f)
                        - fabsf(distance - (through ? 13.0f : 8.0f)) * 0.30f;
        if (quality > best) {
            best = quality;
            found = i;
        }
    }
    return found;
}

static Vec2 pass_direction(const Game *g, int from, Vec2 direction, bool through,
                           float *speed)
{
    int target = pass_target(g, from, direction, through);
    *speed = through ? 20.0f : 14.0f;
    if (target < 0)
        return direction;
    Vec2 point = g->players[target].pos;
    if (through)
        point = bound_player(add(point, scale(direction, 4.0f)));
    Vec2 delta = sub(point, flat(g->ball.pos));
    if (!through)
        *speed = limit(8.0f + sqrtf(dot(delta, delta)) * 0.47f, 10.0f, 17.0f);
    return unit(delta);
}

static void set_skill(Player *p, Motion skill, float duration)
{
    p->skill = skill;
    p->skill_length = duration;
    p->skill_time = 0.0f;
    p->released = false;
}

static void queue_kick(Player *p, Motion skill, float duration, Vec2 direction,
                       float speed, float lift)
{
    set_skill(p, skill, duration);
    p->kick_dir = direction;
    p->kick_speed = speed;
    p->kick_lift = lift;
}

static bool loose_ball_near(const Game *g, const Player *p)
{
    return g->ball.owner < 0 && g->ball.pos.y < 2.34f &&
           dist2(p->pos, flat(g->ball.pos)) < 2.2f * 2.2f;
}

static Vec2 shoot_direction(const Game *g, Vec2 heading)
{
    Vec2 from = flat(g->ball.pos);
    Vec2 goal = {limit(from.x * -0.11f + heading.x * 8.0f, -2.85f, 2.85f), FIELD_Z};
    Vec2 aim = unit(sub(goal, from));
    if (from.z > FIELD_Z - 26.0f && dot(heading, aim) > 0.70f)
        return unit(add(scale(heading, 0.21f), scale(aim, 0.79f)));
    return heading;
}

static void show_action(Game *g, Action action)
{
    g->last_action = action;
    g->last_action_time = 0.95f;
}

static void control_zidane(Game *g, Controls in)
{
    Player *p = &g->players[ZIDANE];
    float strength = sqrtf(dot(in.move, in.move));
    bool has_ball = g->ball.owner == ZIDANE;
    bool busy = p->skill_length > 0.0f;
    bool spinning = busy && p->skill == MOTION_SPIN;
    p->speed = 0.0f;
    if (spinning) {
        p->speed = 6.6f;
        p->pos = bound_player(add(p->pos, scale(forward(p), p->speed * GAME_STEP)));
    } else if (!busy && strength > 0.07f) {
        Vec2 direction = unit(in.move);
        turn_to(p, direction, 18.0f);
        p->speed = (in.run ? 9.0f : 6.0f) * fminf(strength, 1.0f);
        if (has_ball)
            p->speed *= 0.90f;
        p->pos = bound_player(add(p->pos, scale(direction, p->speed * GAME_STEP)));
    }
    if (busy)
        return;

    Vec2 dir = strength > 0.22f ? unit(in.move) : forward(p);
    if ((in.pressed & ACT_TACKLE) && p->cooldown <= 0.0f) {
        p->cooldown = 0.75f;
        if (g->ball.owner >= TEAM_SIZE) {
            Vec2 to_rival = sub(g->players[g->ball.owner].pos, p->pos);
            if (dot(to_rival, to_rival) < 2.05f * 2.05f &&
                dot(dir, unit(to_rival)) > 0.25f) {
                take_ball(g, ZIDANE);
                g->cues |= CUE_STEAL;
            }
        }
        show_action(g, ACT_TACKLE);
        return;
    }
    if (has_ball && (in.pressed & ACT_SPIN)) {
        set_skill(p, MOTION_SPIN, 0.85f);
        show_action(g, ACT_SPIN);
    } else if (has_ball && (in.pressed & ACT_SHOT)) {
        Vec2 aim = shoot_direction(g, dir);
        float lift = g->ball.pos.z > FIELD_Z - 17.0f ? 3.2f : 4.5f;
        p->heading = atan2f(aim.x, aim.z);
        queue_kick(p, MOTION_SHOT, 0.43f, aim, 25.0f, lift);
        show_action(g, ACT_SHOT);
    } else if (!has_ball && (in.pressed & ACT_SHOT) && g->ball.pos.y > 0.96f && loose_ball_near(g, p)) {
        Vec2 aim = shoot_direction(g, dir);
        p->heading = atan2f(aim.x, aim.z);
        queue_kick(p, MOTION_SCISSOR, 1.02f, aim, 26.0f, 3.2f);
        show_action(g, ACT_SHOT);
    } else if (has_ball && (in.pressed & (ACT_PASS | ACT_THROUGH))) {
        bool through = (in.pressed & ACT_THROUGH) != 0;
        float speed;
        Vec2 aim = pass_direction(g, ZIDANE, dir, through, &speed);
        p->heading = atan2f(aim.x, aim.z);
        queue_kick(p, MOTION_PASS, 0.55f, aim, speed, through ? 2.0f : 0.28f);
        show_action(g, through ? ACT_THROUGH : ACT_PASS);
    }
}

static void advance_player(Game *g, int index)
{
    Player *p = &g->players[index];
    p->cooldown = fmaxf(0.0f, p->cooldown - GAME_STEP);
    if (p->skill_length > 0.0f) {
        p->motion = p->skill;
        p->skill_time += GAME_STEP;
        float contact = p->skill == MOTION_SCISSOR ? 0.24f : 0.13f;
        if (p->skill != MOTION_SPIN && !p->released && p->skill_time >= contact) {
            p->released = true;
            if (g->ball.owner == index ||
                (p->skill == MOTION_SCISSOR && g->ball.pos.y > 0.38f && loose_ball_near(g, p))) {
                if (g->ball.owner == index) {
                    Vec2 toe = add(p->pos, scale(p->kick_dir, 0.73f));
                    g->ball.pos = (Vec3){toe.x, BALL_RADIUS + 0.05f, toe.z};
                }
                strike(g, index, p->kick_dir, p->kick_speed, p->kick_lift);
            }
        }
        if (p->skill_time < p->skill_length)
            return;
        p->skill_length = 0.0f;
    }
    p->motion = p->speed > 7.0f ? MOTION_SPRINT : p->speed > 0.5f ? MOTION_JOG : MOTION_IDLE;
    float pace = p->motion == MOTION_IDLE ? 0.52f : 0.8f + p->speed * 0.15f;
    p->gait += GAME_STEP * pace;
    if (p->gait >= 1.0f)
        p->gait -= 1.0f;
}

float player_motion_phase(const Player *p)
{
    return p->skill_length > 0.0f ? fminf(1.0f, p->skill_time / p->skill_length) : p->gait;
}

static void bot_with_ball(Game *g, int i)
{
    Player *p = &g->players[i];
    int team = team_of(i);
    float sign = attack_side(team);
    Vec2 goal = {0.0f, sign * FIELD_Z};
    Vec2 facing = unit(sub(goal, p->pos));
    int rival = nearest_player(g, 1 - team, p->pos, true);
    float pressure = dist2(g->players[rival].pos, p->pos);
    Vec2 aim = facing;
    float speed = 0.0f, lift = 0.28f;

    if (is_keeper(i) && g->owner_time > 0.48f) {
        aim = pass_direction(g, i, facing, true, &speed);
        lift = 2.3f;
    } else if (!is_keeper(i) && p->pos.z * sign > FIELD_Z - 17.0f &&
               fabsf(p->pos.x) < 16.0f && g->owner_time > 0.32f) {
        float lane = g->players[(1 - team) * TEAM_SIZE].pos.x > 0.0f ? -2.2f : 2.2f;
        aim = unit(sub((Vec2){lane, goal.z}, flat(g->ball.pos)));
        speed = 22.0f;
        lift = 2.8f;
    } else if (!is_keeper(i) && g->owner_time > 0.55f && (pressure < 7.0f || g->owner_time > 3.5f)) {
        if (team == 0 && dist2(g->players[ZIDANE].pos, p->pos) < 21.0f * 21.0f &&
            dist2(g->players[ZIDANE].pos, p->pos) > 3.0f * 3.0f) {
            aim = unit(sub(g->players[ZIDANE].pos, p->pos));
            speed = limit(8.0f + sqrtf(dist2(g->players[ZIDANE].pos, p->pos)) * 0.47f, 10.0f, 17.0f);
            if (fabsf(p->pos.x) > 17.0f && p->pos.z > FIELD_Z - 27.0f)
                lift = 5.5f;
        } else {
            aim = pass_direction(g, i, facing, false, &speed);
        }
    }

    if (speed > 0.0f) {
        p->heading = atan2f(aim.x, aim.z);
        queue_kick(p, speed >= 22.0f ? MOTION_SHOT : MOTION_PASS, 0.48f, aim, speed, lift);
    } else if (!is_keeper(i)) {
        run_toward(p, goal, 5.6f);
    }
}

static void update_bots(Game *g)
{
    Vec2 ball = flat(g->ball.pos);
    Vec2 predicted = bound_player(add(ball, scale(flat(g->ball.vel), 0.25f)));
    int owner = g->ball.owner;
    int owner_team = owner < 0 ? -1 : team_of(owner);
    int chaser[2] = {nearest_player(g, 0, predicted, false), nearest_player(g, 1, predicted, false)};

    for (int i = 0; i < PLAYER_COUNT; ++i) {
        if (i == ZIDANE)
            continue;
        Player *p = &g->players[i];
        p->speed = 0.0f;
        int team = team_of(i);
        float sign = attack_side(team);
        if (p->skill_length > 0.0f)
            continue;
        if (owner == i) {
            bot_with_ball(g, i);
        } else if (is_keeper(i)) {
            Vec2 target = {limit(ball.x * 0.25f, -3.04f, 3.04f), -sign * (FIELD_Z - 2.1f)};
            if (owner < 0 && dist2(ball, target) < 5.5f * 5.5f && ball.z * sign < -FIELD_Z + 1.0f)
                target.x = limit(predicted.x, -GOAL_X, GOAL_X);
            run_toward(p, target, 4.2f);
            turn_to(p, sub(ball, p->pos), 12.0f);
        } else if (chaser[team] == i && owner_team != team) {
            bool return_home = owner >= 0 && dist2(p->pos, ball) > 24.0f * 24.0f;
            run_toward(p, return_home ? p->home : predicted, owner < 0 ? 6.35f : 5.7f);
            if (owner >= 0 && g->ball.owner == owner && team_of(owner) != team) {
                Player *carrier = &g->players[owner];
                bool protected = g->owner_time < 0.53f ||
                                 (carrier->skill_length > 0.0f && carrier->skill == MOTION_SPIN);
                if (!protected && p->cooldown <= 0.0f && dist2(p->pos, ball) < 1.28f * 1.28f) {
                    p->cooldown = 1.0f;
                    take_ball(g, i);
                    g->cues |= CUE_STEAL;
                }
            }
        } else {
            float support = owner_team == team ? 4.4f : -2.2f;
            Vec2 target = {p->home.x + ball.x * 0.17f,
                           p->home.z + ball.z * 0.35f + support * sign};
            if (owner < 0 && i != g->ball.last_touch &&
                dist2(p->pos, predicted) < 4.6f * 4.6f) {
                target = predicted;
            }
            run_toward(p, bound_player(target), 4.8f);
        }
    }
}

static void set_restart(Game *g, MatchPhase phase, int team, Vec2 point)
{
    int taker = phase == GOAL_KICK ? TEAM_SIZE * team : nearest_player(g, team, point, true);
    g->phase = phase;
    g->phase_timer = 0.85f;
    g->restart_actor = taker;
    g->restart_team = team;
    g->restart_spot = point;
    g->ball.owner = -1;
    g->ball.vel = (Vec3){0, 0, 0};
    g->ball.pos = (Vec3){point.x, BALL_RADIUS, point.z};
    g->cues |= CUE_WHISTLE;
}

static void move_owned_ball(Game *g)
{
    Ball *b = &g->ball;
    Player *p = &g->players[b->owner];
    Vec2 dir = forward(p);
    float swing = p->speed > 0.5f ? sinf(p->gait * TAU * 2.0f) * 0.16f : 0.0f;
    Vec2 spot = add(add(p->pos, scale(dir, 0.72f)), (Vec2){dir.z * swing, -dir.x * swing});
    Vec2 use = flat(b->pos);
    b->pos.x += (spot.x - use.x) * 0.26f;
    b->pos.z += (spot.z - use.z) * 0.26f;
    b->pos.y += (BALL_RADIUS - b->pos.y) * 0.24f;
    b->roll += sqrtf(dist2(use, flat(b->pos))) / BALL_RADIUS;
    if (p->speed > 0.5f)
        b->roll_heading = p->heading;
}

static void move_free_ball(Game *g)
{
    Ball *b = &g->ball;
    b->pickup_delay = fmaxf(0.0f, b->pickup_delay - GAME_STEP);
    b->vel.y -= 9.81f * GAME_STEP;
    b->pos.x += b->vel.x * GAME_STEP;
    b->pos.y += b->vel.y * GAME_STEP;
    b->pos.z += b->vel.z * GAME_STEP;
    float decay = 0.9972f;
    if (b->pos.y < BALL_RADIUS) {
        b->pos.y = BALL_RADIUS;
        b->vel.y = b->vel.y < -1.25f ? -b->vel.y * 0.54f : 0.0f;
        decay = 0.978f;
    }
    b->vel.x *= decay;
    b->vel.z *= decay;
    float speed2 = dot(flat(b->vel), flat(b->vel));
    if (speed2 > 0.05f) {
        b->roll += sqrtf(speed2) * GAME_STEP / BALL_RADIUS;
        b->roll_heading = atan2f(b->vel.x, b->vel.z);
    }
    float best = FLT_MAX;
    int found = -1;
    for (int i = 0; i < PLAYER_COUNT; ++i) {
        if (i == b->last_touch && b->pickup_delay > 0.0f)
            continue;
        const Player *p = &g->players[i];
        if (i == ZIDANE && p->skill_length > 0.0f && p->skill == MOTION_SCISSOR)
            continue;
        bool keeper = is_keeper(i);
        float reach = keeper ? 1.28f : 0.98f;
        float max_y = keeper ? 1.92f : 0.87f;
        float distance = dist2(p->pos, flat(b->pos));
        if (b->pos.y <= max_y && distance < reach * reach && distance < best) {
            found = i;
            best = distance;
        }
    }
    if (found >= 0)
        take_ball(g, found);
}

static void check_lines(Game *g, Vec3 before)
{
    Ball *b = &g->ball;
    if (fabsf(b->pos.z) >= FIELD_Z + BALL_RADIUS * 0.45f) {
        float side = b->pos.z > 0.0f ? 1.0f : -1.0f;
        int defending = side > 0.0f ? 1 : 0;
        float travel = b->pos.z - before.z;
        float t = fabsf(travel) > 0.0001f ? limit((side * FIELD_Z - before.z) / travel, 0.0f, 1.0f) : 1.0f;
        float x = before.x + (b->pos.x - before.x) * t;
        float y = before.y + (b->pos.y - before.y) * t;
        bool near_post = fabsf(fabsf(x) - GOAL_X) < BALL_RADIUS + 0.09f &&
                         y <= GOAL_Y + BALL_RADIUS;
        bool near_bar = fabsf(y - GOAL_Y) < BALL_RADIUS + 0.09f &&
                        fabsf(x) < GOAL_X + BALL_RADIUS;
        if (b->owner < 0 && (near_post || near_bar)) {
            b->pos.z = side * (FIELD_Z - 0.30f);
            b->vel.z = -side * fabsf(b->vel.z) * 0.64f;
            g->cues |= CUE_POST;
        } else if (fabsf(x) < GOAL_X - 0.10f && y < GOAL_Y - 0.13f) {
            g->scoring_team = 1 - defending;
            ++g->score[g->scoring_team];
            g->restart_team = defending;
            g->phase = GOAL_CELEBRATION;
            g->phase_timer = 2.15f;
            b->owner = -1;
            b->vel = (Vec3){0, 0, 0};
            b->pos.z = side * (FIELD_Z + 1.30f);
            g->cues |= CUE_GOAL;
        } else if (b->last_touch >= 0 && team_of(b->last_touch) == defending) {
            set_restart(g, CORNER, 1 - defending,
                        (Vec2){copysignf(FIELD_X - 0.83f, x), side * (FIELD_Z - 0.84f)});
        } else {
            set_restart(g, GOAL_KICK, defending, (Vec2){0.0f, side * (FIELD_Z - 5.0f)});
        }
    } else if (fabsf(b->pos.x) > FIELD_X + BALL_RADIUS * 0.45f) {
        int next = b->last_touch >= 0 ? 1 - team_of(b->last_touch) : 0;
        set_restart(g, SIDELINE, next, (Vec2){copysignf(FIELD_X - 0.80f, b->pos.x), b->pos.z});
    }
}

static void play_restart(Game *g)
{
    g->phase_timer -= GAME_STEP;
    if (g->phase_timer > 0.0f)
        return;
    if (g->phase == GOAL_CELEBRATION) {
        reset_positions(g, g->restart_team);
        g->phase = KICKOFF;
        g->phase_timer = 0.9f;
        return;
    }
    int who = g->restart_actor;
    if (g->phase != KICKOFF) {
        Player *p = &g->players[who];
        Vec2 center = unit(scale(g->restart_spot, -1.0f));
        p->pos = bound_player(sub(g->restart_spot, scale(center, 0.66f)));
        p->heading = atan2f(center.x, center.z);
        p->skill_length = 0.0f;
        p->motion = MOTION_IDLE;
    } else {
        g->cues |= CUE_WHISTLE;
    }
    take_ball(g, who);
    g->phase = LIVE;
}

void game_step(Game *g, Controls input)
{
    if (g->phase == FULL_TIME)
        return;
    g->time += GAME_STEP;
    g->last_action_time = fmaxf(0.0f, g->last_action_time - GAME_STEP);
    if (g->phase != LIVE) {
        play_restart(g);
        return;
    }
    g->remaining = fmaxf(0.0f, g->remaining - GAME_STEP);
    if (g->remaining <= 0.0f) {
        g->phase = FULL_TIME;
        g->cues |= CUE_WHISTLE;
        return;
    }
    g->owner_time += GAME_STEP;
    control_zidane(g, input);
    update_bots(g);
    for (int i = 0; i < PLAYER_COUNT; ++i)
        advance_player(g, i);
    Vec3 before = g->ball.pos;
    if (g->ball.owner < 0)
        move_free_ball(g);
    else
        move_owned_ball(g);
    check_lines(g, before);
}
