#ifndef __DOUBLE_INTEGRAL_H__
#define __DOUBLE_INTEGRAL_H__

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * One instance per gyro axis.
 * Use multiple instances for 2-axis / 3-axis systems.
 */
typedef struct
{
    /* 1) Fixed bias + temperature feedforward */
    float fixed_zero_bias; /* offline fixed bias, deg/s */
    uint8_t temp_enable;   /* 1: enable temp feedforward */
    float temp_ref;        /* reference temperature, degC */
    float temp_b0;         /* affine temp model b0, deg/s */
    float temp_b1;         /* affine temp model b1, deg/s/degC */

    /* 2) Output branch filter (faster path, low delay first) */
    float out_lp_alpha; /* output LP alpha */

    /* 3) Detect branch filter (robust observation path) */
    float det_lp_alpha;        /* detect LP alpha */
    float hp_alpha;            /* detect HP alpha */
    float motion_energy_alpha; /* motion energy smoothing alpha */

    /* 4) Static confidence and learning gate */
    float stationary_gyro_thresh;   /* threshold for |detect_lp| */
    float stationary_motion_thresh; /* threshold for motion metric */
    float confidence_alpha;         /* smoothing alpha for static_conf */
    float static_learn_threshold;   /* static_conf threshold for updating bias_target */

    /* 5) First integral (debug / observation only) */
    float integral1_decay; /* leakage [0,1] */
    float integral1_max;   /* clamp */

    /* 6) Online bias observer */
    float residual_slow_alpha;    /* LP alpha for residual_slow (slowest path) */
    float k_bias_static;          /* learning rate when static */
    float k_bias_motion;          /* learning rate when moving */
    float bias_target_max;        /* clamp for bias_target */
    float bias_rate_limit_static; /* output rate limit when static, deg/s^2 */
    float bias_rate_limit_motion; /* output rate limit when moving, deg/s^2 */

    /*
     * 7) Deprecated compatibility fields
     * New code should not tune these directly. They are kept only to avoid
     * breaking older call sites and debug readers.
     */
    float dt;                   /* deprecated fixed dt for old API */
    float stationary_hp_thresh; /* deprecated -> stationary_motion_thresh */
    float lp_alpha_stationary;  /* deprecated */
    float lp_alpha_motion;      /* deprecated */
    float lp_alpha_smooth;      /* deprecated */
    float stationary_rate_thresh;    /* deprecated */
    float stationary_angle_thresh;   /* deprecated */
    float stationary_hp_thresh_old;  /* deprecated */
    uint16_t stationary_enter_count; /* deprecated */
    uint16_t stationary_exit_count;  /* deprecated */
    float drift_hysteresis;          /* deprecated */
    uint16_t drift_confirm_count;    /* deprecated */
    float integral2_decay;           /* deprecated */
    float integral2_max;             /* deprecated */
    float bias_kp;                   /* deprecated */
    float bias_ki;                   /* deprecated */
    float bias_integral_max;         /* deprecated */
    float bias_output_max;           /* deprecated */
    float bias_smooth;               /* deprecated */
    float bias_k;                    /* deprecated */
    float bias_rate_limit;           /* deprecated */
} ZeroDriftConfig_t;

typedef struct
{
    float final_gyro;
    float output_branch;
    float detect_gyro;
    float temp_bias;

    float static_conf_raw;
    float static_conf;
    float learn_weight;

    float residual;
    float residual_slow;
    float first_integral;
    float hp_motion;
    float motion_energy;

    float k_eff;
    float rate_limit_eff;
    float bias_target;
    float bias_online;

    uint8_t motion_state; /* 0 moving, 1 transition, 2 static */

    /* deprecated aliases for old debug readers */
    float confidence_static_raw;   /* deprecated -> static_conf_raw */
    float confidence_static;       /* deprecated -> static_conf */
    float confidence_bias_update;  /* deprecated -> learn_weight */
} ZeroDriftDebug_t;

typedef struct
{
    ZeroDriftConfig_t config;

    float fixed_zero_bias;

    float output_lp;
    float detect_lp;
    float detect_hp;
    float last_detect_input;
    float hp_motion;
    float motion_energy;

    float residual;
    float residual_slow;
    float first_integral;

    float bias_target;
    float bias_online;

    /* state judgment quantity */
    float static_conf_raw;
    float static_conf;

    /* learning strength quantity */
    float learn_weight;

    float temp_bias;
    float final_gyro;

    float k_eff;
    float rate_limit_eff;

    float last_dt;
    uint8_t motion_state;
    uint8_t has_first_sample;

    /* deprecated aliases kept only for old readers */
    float confidence_raw;   /* deprecated -> static_conf_raw */
    float confidence_filt;  /* deprecated -> static_conf */
    float confidence_bias_update; /* deprecated -> learn_weight */

    /* deprecated old-chain states kept only for compatibility */
    float second_integral;
    float pid_integral;
    int8_t drift_dir;
    int8_t last_drift_dir;
    uint16_t drift_dir_counter;
    uint16_t stationary_counter;
    uint16_t motion_counter;
    float last_compensation;
    uint8_t enable_fixed_comp;

    uint8_t is_init;
} ZeroDriftComp_t;

void ZeroDriftComp_SetDefaultConfig(ZeroDriftConfig_t *config);
int8_t ZeroDriftComp_Init(ZeroDriftComp_t *comp, const ZeroDriftConfig_t *config, float fixed_bias);

/* Compatibility API: use config.temp_ref and config.dt */
float ZeroDriftComp_Update(ZeroDriftComp_t *comp, float raw_gyro);

/* Preferred API */
float ZeroDriftComp_UpdateEx(ZeroDriftComp_t *comp, float raw_gyro, float temperature, float dt);

int8_t ZeroDriftComp_Reset(ZeroDriftComp_t *comp);
int8_t ZeroDriftComp_GetBias(ZeroDriftComp_t *comp, float *bias, int8_t *dir);
int8_t ZeroDriftComp_GetDebug(const ZeroDriftComp_t *comp, ZeroDriftDebug_t *debug);

#ifdef __cplusplus
}
#endif

#endif /* __DOUBLE_INTEGRAL_H__ */
