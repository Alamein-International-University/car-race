#ifndef RACE_H
#define RACE_H

#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>

#define MIN_CARS 3
#define MAX_CARS 10
#define MAX_NAME_LEN 32
#define MAX_EVENT_LEN 128
#define MAX_RECENT_EVENTS 5
#define MAX_ZONES 2
#define MAX_TURN_HISTORY 2048

typedef enum {
    CAR_WAITING = 0,
    CAR_RUNNING,
    CAR_FINISHED,
    CAR_TEMPORARILY_BLOCKED
} CarStatus;

typedef enum {
    WEATHER_CLEAR = 0,
    WEATHER_RAIN,
    WEATHER_FOG
} Weather;

typedef struct {
    int id;
    char name[MAX_NAME_LEN];
    int base_speed;

    int position;
    CarStatus status;
    int turns_taken;
    int finish_rank;

    bool skip_next_turn;
    int boost_turns_remaining;
    char last_event[MAX_EVENT_LEN];
} Car;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t car_conds[MAX_CARS];
    pthread_cond_t scheduler_cond;
    pthread_cond_t weather_cond;

    Car cars[MAX_CARS];
    int num_cars;
    int finish_line;
    int time_quantum;     
    long step_delay_ms;
    bool bonus_enabled;

    int active_car_index;  
    bool race_over;
    int cycle_number;
    int total_turns;
    int finished_count;
    int finishing_order[MAX_CARS];
    int turn_history[MAX_TURN_HISTORY];
    int turn_history_len;

    char recent_events[MAX_RECENT_EVENTS][MAX_EVENT_LEN];
    int recent_event_count;

    Weather current_weather;
    int boost_zones[MAX_ZONES];
    int boost_zone_count;
    int obstacle_zones[MAX_ZONES];
    int obstacle_zone_count;
} RaceState;

typedef struct {
    RaceState *state;
    int car_index;
} CarThreadArgs;

typedef struct {
    RaceState *state;
    long update_interval_ms;
} WeatherThreadArgs;

void sleep_ms(long ms);
const char *car_status_to_str(CarStatus status);
const char *weather_to_str(Weather weather);
double weather_speed_multiplier(Weather weather);

int race_state_init(RaceState *state, int num_cars, int finish_line,
                    int time_quantum, long step_delay_ms, bool bonus_enabled);
int race_state_destroy(RaceState *state);
void race_add_car(RaceState *state, int index, int id, const char *name, int base_speed);

void race_grant_turn_and_wait(RaceState *state, int car_index);
void race_stop(RaceState *state);

int race_calculate_step_movement(const RaceState *state, const Car *car);
void race_record_car_finished(RaceState *state, int car_index);
void race_apply_track_and_random_events(RaceState *state, Car *car, int prev_pos, int new_pos);
void race_log_event(RaceState *state, const char *message);

bool race_await_weather_tick(RaceState *state, long interval_ms);
void race_update_weather_randomly(RaceState *state);

void *car_thread_func(void *arg);
void *weather_thread_func(void *arg);

void render_initial_config(const RaceState *state);
void render_track_snapshot(RaceState *state, int last_car_index);
void render_final_results(RaceState *state);

#endif 