#include "race.h"

void *weather_thread_func(void *arg) {
    WeatherThreadArgs *args = (WeatherThreadArgs *)arg;
    RaceState *state = args->state;
    long interval_ms = args->update_interval_ms;

    while (race_await_weather_tick(state, interval_ms)) {
        race_update_weather_randomly(state);
    }

    return NULL;
}