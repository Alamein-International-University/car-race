#include "race.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int read_int_in_range(const char *prompt, int min_val, int max_val, int default_val) {
    char buf[64];
    while (1) {
        printf("%s", prompt);
        if (!fgets(buf, sizeof(buf), stdin)) {
            return default_val;
        }
        buf[strcspn(buf, "\r\n")] = '\0';
        if (buf[0] == '\0') {
            return default_val;
        }
        char *endptr = NULL;
        long val = strtol(buf, &endptr, 10);
        if (endptr != buf && *endptr == '\0' && val >= min_val && val <= max_val) {
            return (int)val;
        }
        printf("Please enter an integer between %d and %d.\n", min_val, max_val);
    }
}

static bool read_yes_no(const char *prompt, bool default_yes) {
    char buf[64];
    printf("%s", prompt);
    if (!fgets(buf, sizeof(buf), stdin)) {
        return default_yes;
    }
    buf[strcspn(buf, "\r\n")] = '\0';
    if (buf[0] == '\0') return default_yes;
    return (buf[0] == 'y' || buf[0] == 'Y');
}

int main(void) {
    srand((unsigned int)time(NULL));

    printf("=== Operating Systems (CSE233) - Round-Robin Racing Game (C) ===\n");

    int num_cars = read_int_in_range("Enter number of cars (3 - 10) [default 4]: ", MIN_CARS, MAX_CARS, 4);
    int finish_line = read_int_in_range("Enter finish-line distance (20 - 500) [default 100]: ", 20, 500, 100);
    int time_quantum = read_int_in_range("Enter Time Quantum in simulation steps (1 - 10) [default 2]: ", 1, 10, 2);
    int step_delay_ms = read_int_in_range("Enter step delay in ms (0 - 500) [default 120]: ", 0, 500, 120);
    bool bonus_enabled = read_yes_no("Enable Bonus Features (Weather Thread, Boosts, Obstacles)? (y/n) [default y]: ", true);
    bool use_presets = read_yes_no("Use default car names & speeds? (y/n) [default y]: ", true);

    RaceState state;
    if (race_state_init(&state, num_cars, finish_line, time_quantum, step_delay_ms, bonus_enabled) != 0) {
        fprintf(stderr, "Error: Failed to initialize synchronization primitives.\n");
        return EXIT_FAILURE;
    }

    const char *preset_names[MAX_CARS] = {
        "Apex-GT", "Vortex-R", "Nova-X", "Titan-V8", "Falcon-S",
        "Phantom-9", "Cobalt-Z", "Orion-M", "Blaze-K", "Zephyr-7"
    };
    const int preset_speeds[MAX_CARS] = {4, 5, 3, 4, 6, 3, 5, 4, 5, 3};

    if (use_presets) {
        for (int i = 0; i < num_cars; i++) {
            race_add_car(&state, i, i + 1, preset_names[i], preset_speeds[i]);
        }
    } else {
        char name_buf[MAX_NAME_LEN];
        for (int i = 0; i < num_cars; i++) {
            printf("Car #%d name: ", i + 1);
            if (!fgets(name_buf, sizeof(name_buf), stdin)) {
                snprintf(name_buf, sizeof(name_buf), "Car-%d", i + 1);
            } else {
                name_buf[strcspn(name_buf, "\r\n")] = '\0';
                if (name_buf[0] == '\0') {
                    snprintf(name_buf, sizeof(name_buf), "Car-%d", i + 1);
                }
            }
            char speed_prompt[64];
            snprintf(speed_prompt, sizeof(speed_prompt), "Car #%d base speed (1 - 15) [default 4]: ", i + 1);
            int speed = read_int_in_range(speed_prompt, 1, 15, 4);
            race_add_car(&state, i, i + 1, name_buf, speed);
        }
    }

    render_initial_config(&state);

    pthread_t car_threads[MAX_CARS];
    CarThreadArgs car_args[MAX_CARS];
    for (int i = 0; i < num_cars; i++) {
        car_args[i].state = &state;
        car_args[i].car_index = i;
        if (pthread_create(&car_threads[i], NULL, car_thread_func, &car_args[i]) != 0) {
            fprintf(stderr, "Error: Failed to create thread for car %d.\n", i + 1);
            race_stop(&state);
            for (int j = 0; j < i; j++) pthread_join(car_threads[j], NULL);
            race_state_destroy(&state);
            return EXIT_FAILURE;
        }
    }

    pthread_t weather_thread;
    WeatherThreadArgs weather_args;
    bool weather_started = false;
    if (bonus_enabled) {
        weather_args.state = &state;
        weather_args.update_interval_ms = (step_delay_ms * 6 > 400) ? (step_delay_ms * 6) : 400;
        if (pthread_create(&weather_thread, NULL, weather_thread_func, &weather_args) == 0) {
            weather_started = true;
        }
    }

    while (1) {
        pthread_mutex_lock(&state.mutex);
        bool all_finished = (state.finished_count >= state.num_cars);
        if (!all_finished) {
            state.cycle_number++;
        }
        pthread_mutex_unlock(&state.mutex);

        if (all_finished) {
            break;
        }

        for (int i = 0; i < num_cars; i++) {
            pthread_mutex_lock(&state.mutex);
            bool is_finished = (state.cars[i].status == CAR_FINISHED);
            pthread_mutex_unlock(&state.mutex);

            if (is_finished) {
                continue;
            }

            race_grant_turn_and_wait(&state, i);

            render_track_snapshot(&state, i);
        }
    }

    race_stop(&state);

    for (int i = 0; i < num_cars; i++) {
        pthread_join(car_threads[i], NULL);
    }
    if (weather_started) {
        pthread_join(weather_thread, NULL);
    }

    render_final_results(&state);

    if (race_state_destroy(&state) == 0) {
        printf("[Cleanup] All POSIX threads joined and mutex/condition variables destroyed safely.\n");
    }

    return EXIT_SUCCESS;
}