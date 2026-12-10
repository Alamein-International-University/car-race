#include "race.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void run_headless_race(RaceState *state, bool destroy_after, int *join_errors, int *destroy_rc) {
    pthread_t car_threads[MAX_CARS];
    CarThreadArgs car_args[MAX_CARS];
    pthread_t weather_thread;
    WeatherThreadArgs weather_args;
    bool weather_started = false;

    for (int i = 0; i < state->num_cars; i++) {
        car_args[i].state = state;
        car_args[i].car_index = i;
        assert(pthread_create(&car_threads[i], NULL, car_thread_func, &car_args[i]) == 0);
    }

    if (state->bonus_enabled) {
        weather_args.state = state;
        weather_args.update_interval_ms = 10;
        assert(pthread_create(&weather_thread, NULL, weather_thread_func, &weather_args) == 0);
        weather_started = true;
    }

    while (1) {
        pthread_mutex_lock(&state->mutex);
        bool done = (state->finished_count >= state->num_cars);
        if (!done) state->cycle_number++;
        pthread_mutex_unlock(&state->mutex);
        if (done) break;

        for (int i = 0; i < state->num_cars; i++) {
            pthread_mutex_lock(&state->mutex);
            bool fin = (state->cars[i].status == CAR_FINISHED);
            pthread_mutex_unlock(&state->mutex);
            if (!fin) {
                race_grant_turn_and_wait(state, i);
            }
        }
    }

    race_stop(state);

    int errs = 0;
    for (int i = 0; i < state->num_cars; i++) {
        if (pthread_join(car_threads[i], NULL) != 0) errs++;
    }
    if (weather_started) {
        if (pthread_join(weather_thread, NULL) != 0) errs++;
    }
    if (join_errors) *join_errors = errs;

    if (destroy_after) {
        int rc = race_state_destroy(state);
        if (destroy_rc) *destroy_rc = rc;
    }
}

static void test_normal_race(void) {
    RaceState state;
    assert(race_state_init(&state, 3, 50, 2, 0, false) == 0);
    race_add_car(&state, 0, 1, "CarA", 5);
    race_add_car(&state, 1, 2, "CarB", 5);
    race_add_car(&state, 2, 3, "CarC", 5);

    run_headless_race(&state, false, NULL, NULL);

    for (int i = 0; i < state.turn_history_len; i++) {
        assert(state.turn_history[i] == (i % 3));
    }

    printf("[PASS] Test 1 - Normal Race: Cyclic order verified (%d turns): ", state.turn_history_len);
    for (int i = 0; i < state.turn_history_len; i++) printf("%d ", state.turn_history[i]);
    printf("\n");

    assert(race_state_destroy(&state) == 0);
}

static void test_different_time_quantum(void) {
    RaceState s1, s4;
    assert(race_state_init(&s1, 3, 80, 1, 0, false) == 0);
    assert(race_state_init(&s4, 3, 80, 4, 0, false) == 0);

    for (int i = 0; i < 3; i++) {
        race_add_car(&s1, i, i + 1, "Car", 4);
        race_add_car(&s4, i, i + 1, "Car", 4);
    }

    run_headless_race(&s1, false, NULL, NULL);
    run_headless_race(&s4, false, NULL, NULL);

    assert(s1.cars[0].turns_taken == 20);
    assert(s4.cars[0].turns_taken == 5);

    printf("[PASS] Test 2 - Different Time Quantum: Q=1 took %d turns/car (4 units/turn), "
           "Q=4 took %d turns/car (16 units/turn).\n",
           s1.cars[0].turns_taken, s4.cars[0].turns_taken);

    assert(race_state_destroy(&s1) == 0);
    assert(race_state_destroy(&s4) == 0);
}

static void test_car_finishes_early(void) {
    RaceState state;
    assert(race_state_init(&state, 3, 60, 2, 0, false) == 0);
    race_add_car(&state, 0, 1, "FastCar", 15);
    race_add_car(&state, 1, 2, "SlowCar1", 3);
    race_add_car(&state, 2, 3, "SlowCar2", 3);

    run_headless_race(&state, false, NULL, NULL);

    assert(state.cars[0].turns_taken == 2); /* Finishes in 2 turns (30 + 30 = 60) */
    assert(state.finishing_order[0] == 0);

    int last_fast_idx = -1;
    for (int i = 0; i < state.turn_history_len; i++) {
        if (state.turn_history[i] == 0) last_fast_idx = i;
    }
    assert(last_fast_idx == 3); /* Turn indices: 0,1,2, 0, 1,2,1,2... */

    printf("[PASS] Test 3 - Car Finishes Early: FastCar finished in %d turns and was skipped afterward. Turns: ",
           state.cars[0].turns_taken);
    for (int i = 0; i < state.turn_history_len; i++) printf("%d ", state.turn_history[i]);
    printf("\n");

    assert(race_state_destroy(&state) == 0);
}

static void test_simultaneous_access(void) {
    RaceState state;
    assert(race_state_init(&state, 6, 80, 2, 2, true) == 0);
    for (int i = 0; i < 6; i++) {
        char name[MAX_NAME_LEN];
        snprintf(name, sizeof(name), "Racer-%d", i + 1);
        race_add_car(&state, i, i + 1, name, 3 + (i % 3));
    }

    run_headless_race(&state, false, NULL, NULL);

    bool seen[6] = {false};
    assert(state.finished_count == 6);
    for (int i = 0; i < 6; i++) {
        int car_idx = state.finishing_order[i];
        assert(car_idx >= 0 && car_idx < 6);
        assert(!seen[car_idx]);
        seen[car_idx] = true;
        assert(state.cars[car_idx].position == 80);
        assert(state.cars[car_idx].status == CAR_FINISHED);
    }

    printf("[PASS] Test 4 - Simultaneous Access: 6 CarThreads + WeatherThread updated shared state safely.\n");
    assert(race_state_destroy(&state) == 0);
}

static void test_termination_and_cleanup(void) {
    RaceState state;
    assert(race_state_init(&state, 3, 50, 2, 1, true) == 0);
    race_add_car(&state, 0, 1, "C1", 6);
    race_add_car(&state, 1, 2, "C2", 5);
    race_add_car(&state, 2, 3, "C3", 4);

    int join_errors = -1;
    int destroy_rc = -1;
    run_headless_race(&state, true, &join_errors, &destroy_rc);

    assert(state.race_over == true);
    assert(state.finished_count == 3);
    assert(join_errors == 0);
    assert(destroy_rc == 0);

    printf("[PASS] Test 5 - Race Termination: Scheduler stopped cleanly once all cars finished.\n");
    printf("[PASS] Test 6 - Thread Cleanup: All pthreads joined (errors=0) and mutex/conds destroyed (rc=0).\n");
}

int main(void) {
    srand(42);

    printf("============================================================\n");
    printf("     CSE233 (C / pthreads) - AUTOMATED TEST SUITE\n");
    printf("============================================================\n\n");

    test_normal_race();
    test_different_time_quantum();
    test_car_finishes_early();
    test_simultaneous_access();
    test_termination_and_cleanup();

    printf("\n============================================================\n");
    printf("ALL 6 REQUIRED TEST CASES PASSED SUCCESSFULLY!\n");
    printf("============================================================\n");
    return EXIT_SUCCESS;
}