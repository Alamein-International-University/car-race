#include "race.h"

#include <stdio.h>

void *car_thread_func(void *arg) {
    CarThreadArgs *args = (CarThreadArgs *)arg;
    RaceState *state = args->state;
    int idx = args->car_index;
    Car *car = &state->cars[idx];

    pthread_mutex_lock(&state->mutex);

    while (!state->race_over && car->status != CAR_FINISHED) {
        while (state->active_car_index != idx && !state->race_over) {
            pthread_cond_wait(&state->car_conds[idx], &state->mutex);
        }

        if (state->race_over || car->status == CAR_FINISHED) {
            break;
        }

        if (car->skip_next_turn) {
            car->status = CAR_TEMPORARILY_BLOCKED;
            car->skip_next_turn = false;
            snprintf(car->last_event, MAX_EVENT_LEN, "Blocked (skipped turn)");

            char msg[MAX_EVENT_LEN];
            snprintf(msg, MAX_EVENT_LEN, "%s skipped its turn due to block/obstacle.", car->name);
            race_log_event(state, msg);

            if (state->step_delay_ms > 0) {
                long delay = state->step_delay_ms;
                pthread_mutex_unlock(&state->mutex);
                sleep_ms(delay);
                pthread_mutex_lock(&state->mutex);
            }

            if (!state->race_over && car->status != CAR_FINISHED) {
                car->status = CAR_WAITING;
            }
        } else {
            car->status = CAR_RUNNING;
            snprintf(car->last_event, MAX_EVENT_LEN, "Running");

            for (int step = 0; step < state->time_quantum; step++) {
                if (state->race_over) break;

                if (state->step_delay_ms > 0) {
                    long delay = state->step_delay_ms;
                    pthread_mutex_unlock(&state->mutex);
                    sleep_ms(delay);
                    pthread_mutex_lock(&state->mutex);
                }

                if (state->race_over) break;

                int prev_pos = car->position;
                int move = race_calculate_step_movement(state, car);
                int new_pos = prev_pos + move;

                if (new_pos >= state->finish_line) {
                    car->position = state->finish_line;
                    car->status = CAR_FINISHED;
                    race_record_car_finished(state, idx);
                    break;
                } else {
                    car->position = new_pos;
                    if (state->bonus_enabled) {
                        race_apply_track_and_random_events(state, car, prev_pos, new_pos);
                        if (car->skip_next_turn) {
                            break;
                        }
                    }
                }
            }

            if (car->boost_turns_remaining > 0) {
                car->boost_turns_remaining--;
            }

            if (car->status == CAR_RUNNING) {
                car->status = CAR_WAITING;
            }
        }

        car->turns_taken++;

        state->active_car_index = -1;
        pthread_cond_signal(&state->scheduler_cond);
    }

    pthread_mutex_unlock(&state->mutex);
    return NULL;
}