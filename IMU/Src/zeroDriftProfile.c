/**
 * @file zeroDriftProfile.c
 * @brief High-level zero-drift profile to low-level config mapping
 */

#include "zeroDriftProfile.h"

#include <stddef.h>
#include <string.h>

#define ZERO_DRIFT_PROFILE_DEFAULT_DT (0.01f)
#define ZERO_DRIFT_PROFILE_MIN_DT (0.0001f)
#define ZERO_DRIFT_PROFILE_MAX_DT (1.0f)

static float ZeroDriftProfile_Max(float a, float b)
{
    return (a > b) ? a : b;
}

static float ZeroDriftProfile_PositiveOrDefault(float value, float fallback)
{
    if (value > 0.0f)
    {
        return value;
    }
    return fallback;
}

static float ZeroDriftProfile_GetDt(float dt_sec)
{
    if (dt_sec >= ZERO_DRIFT_PROFILE_MIN_DT && dt_sec <= ZERO_DRIFT_PROFILE_MAX_DT)
    {
        return dt_sec;
    }
    return ZERO_DRIFT_PROFILE_DEFAULT_DT;
}

float ZeroDriftProfile_TauToUpdateAlpha(float tau_sec, float dt_sec)
{
    float dt = ZeroDriftProfile_GetDt(dt_sec);
    float tau = ZeroDriftProfile_PositiveOrDefault(tau_sec, dt);

    return dt / (tau + dt);
}

float ZeroDriftProfile_TauToRetain(float tau_sec, float dt_sec)
{
    float dt = ZeroDriftProfile_GetDt(dt_sec);
    float tau = ZeroDriftProfile_PositiveOrDefault(tau_sec, dt);

    return tau / (tau + dt);
}

void ZeroDriftProfile_SetDefault(ZeroDriftProfile_t *profile)
{
    if (profile == NULL)
    {
        return;
    }

    memset(profile, 0, sizeof(*profile));

    profile->dt = ZERO_DRIFT_PROFILE_DEFAULT_DT;
    profile->out_lp_tau_sec = 0.008f;
    profile->det_lp_tau_sec = 0.090f;
    profile->hp_tau_sec = 0.320f;
    profile->motion_energy_tau_sec = 0.115f;
    profile->static_conf_tau_sec = 0.070f;
    profile->residual_slow_tau_sec = 0.190f;

    profile->gyro_noise_std = 0.0f;
    profile->motion_noise_std = 0.0f;
    profile->stationary_gyro_k = 5.0f;
    profile->stationary_motion_k = 4.0f;
    profile->stationary_gyro_min = 0.60f;
    profile->stationary_motion_min = 0.05f;
}

void ZeroDriftProfile_SetOisPreset(ZeroDriftProfile_t *profile, float dt_sec)
{
    if (profile == NULL)
    {
        return;
    }

    ZeroDriftProfile_SetDefault(profile);
    profile->dt = ZeroDriftProfile_GetDt(dt_sec);
}

void ZeroDriftProfile_SetNoisePicture(ZeroDriftProfile_t *profile,
                                      float gyro_noise_std,
                                      float motion_noise_std)
{
    if (profile == NULL)
    {
        return;
    }

    if (gyro_noise_std > 0.0f)
    {
        profile->gyro_noise_std = gyro_noise_std;
    }
    if (motion_noise_std > 0.0f)
    {
        profile->motion_noise_std = motion_noise_std;
    }
}

int8_t ZeroDriftProfile_Apply(ZeroDriftConfig_t *config, const ZeroDriftProfile_t *profile)
{
    float dt;
    float gyro_thresh;
    float motion_thresh;

    if (config == NULL || profile == NULL)
    {
        return -1;
    }

    dt = ZeroDriftProfile_GetDt(profile->dt);

    config->dt = dt;
    config->out_lp_alpha = ZeroDriftProfile_TauToUpdateAlpha(profile->out_lp_tau_sec, dt);
    config->det_lp_alpha = ZeroDriftProfile_TauToUpdateAlpha(profile->det_lp_tau_sec, dt);
    config->hp_alpha = ZeroDriftProfile_TauToRetain(profile->hp_tau_sec, dt);
    config->motion_energy_alpha = ZeroDriftProfile_TauToUpdateAlpha(profile->motion_energy_tau_sec, dt);
    config->confidence_alpha = ZeroDriftProfile_TauToRetain(profile->static_conf_tau_sec, dt);
    config->residual_slow_alpha = ZeroDriftProfile_TauToUpdateAlpha(profile->residual_slow_tau_sec, dt);

    gyro_thresh = config->stationary_gyro_thresh;
    if (profile->gyro_noise_std > 0.0f && profile->stationary_gyro_k > 0.0f)
    {
        gyro_thresh = profile->stationary_gyro_k * profile->gyro_noise_std;
    }
    gyro_thresh = ZeroDriftProfile_Max(gyro_thresh, profile->stationary_gyro_min);

    motion_thresh = config->stationary_motion_thresh;
    if (profile->motion_noise_std > 0.0f && profile->stationary_motion_k > 0.0f)
    {
        motion_thresh = profile->stationary_motion_k * profile->motion_noise_std;
    }
    motion_thresh = ZeroDriftProfile_Max(motion_thresh, profile->stationary_motion_min);

    config->stationary_gyro_thresh = gyro_thresh;
    config->stationary_motion_thresh = motion_thresh;
    config->stationary_hp_thresh = motion_thresh;

    return 0;
}
