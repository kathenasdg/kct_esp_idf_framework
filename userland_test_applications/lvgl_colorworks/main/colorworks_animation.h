///
/// @file colorworks_animation.h
///
/// @brief Deterministic, frame-rate-independent fireworks flight model.
///
/// Developer: Philip Wyett <development.group@kathenas.org>, All rights reserved.
///
/// License: GPL-3.0-or-later
///

#pragma once

#include <stdbool.h>
#include <stdint.h>

// A fixed rocket pool avoids allocating memory during the animation.
// Each salvo completes before the next two-second launch interval.
enum {
    KCT_COLORWORKS_MAX_ROCKETS = 8,
    KCT_COLORWORKS_SPARKS = 16,
    KCT_COLORWORKS_SALVO_PERIOD_MILLISECONDS = 2000
};

typedef enum {
    KCT_COLORWORKS_IDLE = 0,
    KCT_COLORWORKS_FLIGHT,
    KCT_COLORWORKS_EXPLOSION
} kct_colorworks_phase;

/// @brief Individual flight path, colour family and launch timing.
typedef struct {
    int32_t launch_x;
    int32_t launch_y;
    int32_t burst_x;
    int32_t burst_y;
    int64_t starts_milliseconds;
    uint16_t flight_milliseconds;
    uint16_t explosion_milliseconds;
    uint8_t palette;
    bool scheduled;
} kct_colorworks_rocket;

/// @brief Animation state; the caller retains ownership of all memory.
typedef struct {
    kct_colorworks_rocket rockets[KCT_COLORWORKS_MAX_ROCKETS];
    int32_t width;
    int32_t height;
    int64_t next_salvo_milliseconds;
    uint32_t random_state;
    uint32_t salvo_number;
    uint8_t last_salvo_count;
    bool initialised;
} kct_colorworks_animation;

/// @brief One rocket's position and phase at a particular time.
typedef struct {
    kct_colorworks_phase phase;
    int32_t x;
    int32_t y;
    uint8_t opacity;
} kct_colorworks_sample;

/// @brief Reset the simulation for the current display dimensions.
/// @return False for screens too small to show rockets and the FPS header.
bool kct_colorworks_animation_initialize(kct_colorworks_animation *scene,
    int32_t width, int32_t height, int64_t now_milliseconds);

/// @brief Start the next salvo if it is due, cycling 2, 4, 6, 8.
/// @return True only if a new salvo began; no backlog is launched.
bool kct_colorworks_animation_step(kct_colorworks_animation *scene,
    int64_t now_milliseconds);

/// @brief Sample one rocket without modifying the animation state.
kct_colorworks_sample kct_colorworks_animation_rocket(
    const kct_colorworks_animation *scene, uint8_t rocket_index,
    int64_t now_milliseconds);

/// @brief Shared integer calculations for all sixteen sparks in one frame.
/// @details Compute this once per rocket per animation update; no heap use.
typedef struct {
    kct_colorworks_sample centre;
    int32_t distance[4];
    int32_t gravity_drop;
} kct_colorworks_explosion_frame;

/// @brief Calculate the rocket's shared explosion data once per frame.
kct_colorworks_explosion_frame kct_colorworks_animation_explosion(
    const kct_colorworks_animation *scene, uint8_t rocket_index,
    int64_t now_milliseconds);

/// @brief Project one spark from the precomputed frame, without division.
kct_colorworks_sample kct_colorworks_animation_spark(
    const kct_colorworks_explosion_frame *frame, uint8_t spark_index);

// End of file.
