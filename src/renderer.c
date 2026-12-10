#include "race.h"

#include <stdio.h>

#define TRACK_WIDTH 40

void render_initial_config(const RaceState *state) {
    printf("============================================================\n");
    printf("      ROUND-ROBIN RACING GAME (C / pthreads) - CONFIG\n");
    printf("============================================================\n");
    printf("Finish Line Distance : %d units\n", state->finish_line);
    printf("Time Quantum         : %d simulation step(s) per turn\n", state->time_quantum);
    printf("Bonus Features       : %s\n",
           state->bonus_enabled ? "ENABLED (Weather Thread, Boosts, Obstacles)" : "DISABLED (Core Mode)");
    if (state->bonus_enabled && state->boost_zone_count > 0) {
        printf("Boost Zones          : [%d, %d]\n", state->boost_zones[0], state->boost_zones[1]);
        printf("Obstacle Zones       : [%d, %d]\n", state->obstacle_zones[0], state->obstacle_zones[1]);
    }
    printf("------------------------------------------------------------\n");
    printf("%-4s %-14s %-12s %-10s %-10s\n", "ID", "Car Name", "Base Speed", "Position", "Status");
    for (int i = 0; i < state->num_cars; i++) {
        const Car *c = &state->cars[i];
        printf("%-4d %-14s %-12d %-10d %-10s\n",
               c->id, c->name, c->base_speed, c->position, car_status_to_str(c->status));
    }
    printf("============================================================\n\n");
}

void render_track_snapshot(RaceState *state, int last_car_index) {
    pthread_mutex_lock(&state->mutex);

    const Car *last_car = &state->cars[last_car_index];
    printf("---------------------------------------------------------------------------\n");
    printf("Cycle: %-3d | Turn: %-3d | Just Ran: %-12s | Weather: %s\n",
           state->cycle_number,
           state->total_turns,
           last_car->name,
           state->bonus_enabled ? weather_to_str(state->current_weather) : "N/A");
    printf("---------------------------------------------------------------------------\n");

    for (int i = 0; i < state->num_cars; i++) {
        const Car *c = &state->cars[i];
        int filled = (int)(((double)c->position / state->finish_line) * TRACK_WIDTH + 0.5);
        if (filled < 0) filled = 0;
        if (filled > TRACK_WIDTH) filled = TRACK_WIDTH;

        char bar[TRACK_WIDTH + 1];
        for (int j = 0; j < TRACK_WIDTH; j++) {
            if (j < filled) bar[j] = '=';
            else if (j == filled && c->status != CAR_FINISHED) bar[j] = '>';
            else bar[j] = ' ';
        }
        bar[TRACK_WIDTH] = '\0';

        char marker = (i == last_car_index) ? '*' : ' ';
        printf("%c %-12s [%s] %3d/%-3d | %-8s | %s\n",
               marker,
               c->name,
               bar,
               c->position,
               state->finish_line,
               car_status_to_str(c->status),
               c->last_event);
    }

    if (state->recent_event_count > 0) {
        printf("Recent Events:\n");
        for (int i = 0; i < state->recent_event_count; i++) {
            printf("  - %s\n", state->recent_events[i]);
        }
    }
    printf("\n");
    fflush(stdout);

    pthread_mutex_unlock(&state->mutex);
}

void render_final_results(RaceState *state) {
    pthread_mutex_lock(&state->mutex);

    printf("============================================================\n");
    printf("                     FINAL RACE RESULTS\n");
    printf("============================================================\n");
    printf("%-6s %-14s %-12s %-10s %-10s\n",
           "Rank", "Car Name", "Final Pos", "Turns", "Status");
    printf("------------------------------------------------------------\n");

    for (int i = 0; i < state->finished_count; i++) {
        const Car *c = &state->cars[state->finishing_order[i]];
        printf("#%-5d %-14s %-12d %-10d %-10s\n",
               c->finish_rank,
               c->name,
               c->position,
               c->turns_taken,
               car_status_to_str(c->status));
    }

    if (state->finished_count > 0) {
        const Car *winner = &state->cars[state->finishing_order[0]];
        printf("------------------------------------------------------------\n");
        printf("CHAMPION: %s (Completed in %d turns)\n", winner->name, winner->turns_taken);
    }
    printf("Total Round-Robin Cycles : %d\n", state->cycle_number);
    printf("Total Scheduled Turns    : %d\n", state->total_turns);
    printf("============================================================\n");

    pthread_mutex_unlock(&state->mutex);
}