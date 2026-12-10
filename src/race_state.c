#include "race.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void sleep_ms(long ms) {
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }
}

const char *car_status_to_str(CarStatus status) {
    switch (status) {
        case CAR_WAITING:             return "WAITING";
        case CAR_RUNNING:             return "RUNNING";
        case CAR_FINISHED:            return "FINISHED";
        case CAR_TEMPORARILY_BLOCKED: return "BLOCKED";
        default:                      return "UNKNOWN";
    }
}

const char *weather_to_str(Weather weather) {
    switch (weather) {
        case WEATHER_CLEAR: return "Clear";
        case WEATHER_RAIN:  return "Rain";
        case WEATHER_FOG:   return "Fog";
        default:            return "Unknown";
    }
}

double weather_speed_multiplier(Weather weather) {
    switch (weather) {
        case WEATHER_CLEAR: return 1.00;
        case WEATHER_RAIN:  return 0.75;
        case WEATHER_FOG:   return 0.60;
        default:            return 1.00;
    }
}

int race_state_init(RaceState *state, int num_cars, int finish_line,
                    int time_quantum, long step_delay_ms, bool bonus_enabled) {
    memset(state, 0, sizeof(RaceState));

    if (pthread_mutex_init(&state->mutex, NULL) != 0) {
        return -1;
    }
    if (pthread_cond_init(&state->scheduler_cond, NULL) != 0) {
        pthread_mutex_destroy(&state->mutex);
        return -1;
    }
    if (pthread_cond_init(&state->weather_cond, NULL) != 0) {
        pthread_cond_destroy(&state->scheduler_cond);
        pthread_mutex_destroy(&state->mutex);
        return -1;
    }

    for (int i = 0; i < num_cars; i++) {
        if (pthread_cond_init(&state->car_conds[i], NULL) != 0) {
            for (int j = 0; j < i; j++) {
                pthread_cond_destroy(&state->car_conds[j]);
            }
            pthread_cond_destroy(&state->weather_cond);
            pthread_cond_destroy(&state->scheduler_cond);
            pthread_mutex_destroy(&state->mutex);
            return -1;
        }
    }

    state->num_cars = num_cars;
    state->finish_line = finish_line;
    state->time_quantum = time_quantum;
    state->step_delay_ms = step_delay_ms;
    state->bonus_enabled = bonus_enabled;

    state->active_car_index = -1;
    state->race_over = false;
    state->cycle_number = 0;
    state->total_turns = 0;
    state->finished_count = 0;
    state->turn_history_len = 0;
    state->recent_event_count = 0;
    state->current_weather = WEATHER_CLEAR;

    if (bonus_enabled && finish_line >= 20) {
        state->boost_zones[0] = (int)(finish_line * 0.25);
        state->boost_zones[1] = (int)(finish_line * 0.65);
        state->boost_zone_count = 2;

        state->obstacle_zones[0] = (int)(finish_line * 0.45);
        state->obstacle_zones[1] = (int)(finish_line * 0.80);
        state->obstacle_zone_count = 2;
    }

    return 0;
}

int race_state_destroy(RaceState *state) {
    int rc = 0;
    for (int i = 0; i < state->num_cars; i++) {
        if (pthread_cond_destroy(&state->car_conds[i]) != 0) rc = -1;
    }
    if (pthread_cond_destroy(&state->weather_cond) != 0) rc = -1;
    if (pthread_cond_destroy(&state->scheduler_cond) != 0) rc = -1;
    if (pthread_mutex_destroy(&state->mutex) != 0) rc = -1;
    return rc;
}

void race_add_car(RaceState *state, int index, int id, const char *name, int base_speed) {
    Car *c = &state->cars[index];
    c->id = id;
    snprintf(c->name, MAX_NAME_LEN, "%s", name);
    c->base_speed = base_speed;
    c->position = 0;
    c->status = CAR_WAITING;
    c->turns_taken = 0;
    c->finish_rank = 0;
    c->skip_next_turn = false;
    c->boost_turns_remaining = 0;
    snprintf(c->last_event, MAX_EVENT_LEN, "Ready");
}

void race_grant_turn_and_wait(RaceState *state, int car_index) {
    pthread_mutex_lock(&state->mutex);

    if (state->race_over || state->cars[car_index].status == CAR_FINISHED) {
        pthread_mutex_unlock(&state->mutex);
        return;
    }

    state->total_turns++;
    if (state->turn_history_len < MAX_TURN_HISTORY) {
        state->turn_history[state->turn_history_len++] = car_index;
    }

    state->active_car_index = car_index;
    pthread_cond_signal(&state->car_conds[car_index]);

    while (state->active_car_index != -1 && !state->race_over) {
        pthread_cond_wait(&state->scheduler_cond, &state->mutex);
    }

    pthread_mutex_unlock(&state->mutex);
}

void race_stop(RaceState *state) {
    pthread_mutex_lock(&state->mutex);
    state->race_over = true;
    state->active_car_index = -1;

    for (int i = 0; i < state->num_cars; i++) {
        pthread_cond_broadcast(&state->car_conds[i]);
    }
    pthread_cond_broadcast(&state->scheduler_cond);
    pthread_cond_broadcast(&state->weather_cond);

    pthread_mutex_unlock(&state->mutex);
}

int race_calculate_step_movement(const RaceState *state, const Car *car) {
    double speed = (double)car->base_speed;
    if (state->bonus_enabled) {
        speed *= weather_speed_multiplier(state->current_weather);
        if (car->boost_turns_remaining > 0) {
            speed *= 1.5;
        }
    }
    int step = (int)(speed + 0.5);
    return (step < 1) ? 1 : step;
}

void race_log_event(RaceState *state, const char *message) {
    if (state->recent_event_count < MAX_RECENT_EVENTS) {
        snprintf(state->recent_events[state->recent_event_count], MAX_EVENT_LEN, "%s", message);
        state->recent_event_count++;
    } else {
        for (int i = 1; i < MAX_RECENT_EVENTS; i++) {
            memcpy(state->recent_events[i - 1], state->recent_events[i], MAX_EVENT_LEN);
        }
        snprintf(state->recent_events[MAX_RECENT_EVENTS - 1], MAX_EVENT_LEN, "%s", message);
    }
}

void race_record_car_finished(RaceState *state, int car_index) {
    Car *car = &state->cars[car_index];
    state->finishing_order[state->finished_count] = car_index;
    state->finished_count++;
    car->finish_rank = state->finished_count;

    char msg[MAX_EVENT_LEN];
    if (state->finished_count == 1) {
        snprintf(car->last_event, MAX_EVENT_LEN, "WINNER! First across finish!");
        snprintf(msg, MAX_EVENT_LEN, ">>> WINNER DECLARED: %s reached the finish line first! <<<", car->name);
    } else {
        snprintf(car->last_event, MAX_EVENT_LEN, "Finished (#%d)", state->finished_count);
        snprintf(msg, MAX_EVENT_LEN, "%s finished in position #%d.", car->name, state->finished_count);
    }
    race_log_event(state, msg);
}

void race_apply_track_and_random_events(RaceState *state, Car *car, int prev_pos, int new_pos) {
    char msg[MAX_EVENT_LEN];

    for (int i = 0; i < state->boost_zone_count; i++) {
        int zone = state->boost_zones[i];
        if (prev_pos < zone && new_pos >= zone) {
            car->boost_turns_remaining = 2;
            snprintf(car->last_event, MAX_EVENT_LEN, "Boost Zone! (+50%% speed, 2 turns)");
            snprintf(msg, MAX_EVENT_LEN, "%s entered a BOOST ZONE at %d!", car->name, zone);
            race_log_event(state, msg);
            return;
        }
    }

    for (int i = 0; i < state->obstacle_zone_count; i++) {
        int zone = state->obstacle_zones[i];
        if (prev_pos < zone && new_pos >= zone) {
            car->skip_next_turn = true;
            car->status = CAR_TEMPORARILY_BLOCKED;
            snprintf(car->last_event, MAX_EVENT_LEN, "Hit Obstacle! Loses next turn");
            snprintf(msg, MAX_EVENT_LEN, "%s hit an OBSTACLE at %d and loses next turn!", car->name, zone);
            race_log_event(state, msg);
            return;
        }
    }

    int roll = rand() % 100;
    if (roll < 4) {
        car->skip_next_turn = true;
        car->status = CAR_TEMPORARILY_BLOCKED;
        snprintf(car->last_event, MAX_EVENT_LEN, "Breakdown! Loses next turn");
        snprintf(msg, MAX_EVENT_LEN, "%s suffered a temporary breakdown!", car->name);
        race_log_event(state, msg);
    } else if (roll < 8) {
        car->boost_turns_remaining = 1;
        snprintf(car->last_event, MAX_EVENT_LEN, "Nitro Surge! (+50%% speed)");
        snprintf(msg, MAX_EVENT_LEN, "%s triggered a short nitro boost!", car->name);
        race_log_event(state, msg);
    }
}

bool race_await_weather_tick(RaceState *state, long interval_ms) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    long total_nsec = ts.tv_nsec + (interval_ms % 1000) * 1000000L;
    ts.tv_sec += (interval_ms / 1000) + (total_nsec / 1000000000L);
    ts.tv_nsec = total_nsec % 1000000000L;

    pthread_mutex_lock(&state->mutex);
    int rc = 0;
    while (!state->race_over && rc != ETIMEDOUT) {
        rc = pthread_cond_timedwait(&state->weather_cond, &state->mutex, &ts);
    }
    bool keep_running = !state->race_over;
    pthread_mutex_unlock(&state->mutex);

    return keep_running;
}

void race_update_weather_randomly(RaceState *state) {
    pthread_mutex_lock(&state->mutex);
    if (!state->race_over) {
        Weather next = (Weather)(rand() % 3);
        if (next != state->current_weather) {
            state->current_weather = next;
            char msg[MAX_EVENT_LEN];
            snprintf(msg, MAX_EVENT_LEN, "[WEATHER] Changed to %s (Speed x%.2f)",
                     weather_to_str(next), weather_speed_multiplier(next));
            race_log_event(state, msg);
        }
    }
    pthread_mutex_unlock(&state->mutex);
}