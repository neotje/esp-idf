/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_bt_device.h"
#include "esp_gap_bt_api.h"
#include "esp_a2dp_api.h"

#include "bt_app_core_utils.h"
#include "bredr_app_common_utils.h"
#include "a2dp_sink_common_utils.h"
#include "a2dp_utils_tags.h"
#if CONFIG_EXAMPLE_A2DP_SINK_USE_EXTERNAL_CODEC == FALSE
#include "a2dp_sink_int_codec_utils.h"
#else
#include "a2dp_sink_ext_codec_utils.h"
#endif

/* device name */
static const char local_device_name[] = CONFIG_EXAMPLE_LOCAL_DEVICE_NAME;

/* event for stack up */
enum {
    BT_APP_EVT_STACK_UP = 0,
};

#if CONFIG_EXAMPLE_USE_CUSTOM_CODEC_PLUGIN
/********************************
 * CUSTOM CODEC PLUGIN EXAMPLE
 *******************************/

static const char *CUSTOM_CODEC_TAG = "CUSTOM_CODEC";

/* Custom decoder context - holds codec state */
typedef struct {
    uint32_t sample_rate;
    uint8_t channels;
    uint32_t frames_decoded;
} custom_codec_context_t;

/**
 * @brief Build capability bytes for custom codec
 */
static esp_err_t custom_codec_bld_cap(const esp_a2d_mcc_t *mcc, uint8_t *p_codec_info, uint8_t *p_codec_info_len)
{
    ESP_LOGI(CUSTOM_CODEC_TAG, "Building capability bytes");
    
    /* Example: Simple SBC capability structure (8 bytes) */
    p_codec_info[0] = 0xFF;  // Sampling frequency: all supported
    p_codec_info[1] = 0xFF;  // Channel mode: all supported
    p_codec_info[2] = 0x02;  // Block length
    p_codec_info[3] = 0x35;  // Subbands and allocation method
    p_codec_info[4] = 0x02;  // Min bitpool
    p_codec_info[5] = 0xFA;  // Max bitpool (250)
    p_codec_info[6] = 0x00;
    p_codec_info[7] = 0x00;
    
    *p_codec_info_len = 8;
    
    ESP_LOGI(CUSTOM_CODEC_TAG, "Capability: %d bytes", *p_codec_info_len);
    return ESP_OK;
}

/**
 * @brief Initialize decoder context
 */
static esp_err_t custom_codec_init_ctx(const esp_a2d_mcc_t *mcc, void **p_ctx)
{
    ESP_LOGI(CUSTOM_CODEC_TAG, "Initializing decoder context");
    
    custom_codec_context_t *decoder_ctx = (custom_codec_context_t *)malloc(sizeof(custom_codec_context_t));
    if (!decoder_ctx) {
        ESP_LOGE(CUSTOM_CODEC_TAG, "Failed to allocate decoder context");
        return ESP_ERR_NO_MEM;
    }
    
    decoder_ctx->sample_rate = 44100;  // Example
    decoder_ctx->channels = 2;          // Stereo
    decoder_ctx->frames_decoded = 0;
    
    *p_ctx = decoder_ctx;
    
    ESP_LOGI(CUSTOM_CODEC_TAG, "Decoder initialized: %lu Hz, %d channels", 
             decoder_ctx->sample_rate, decoder_ctx->channels);
    return ESP_OK;
}

/**
 * @brief Decode audio frame (NO ACTUAL DECODING - just logs)
 */
static esp_err_t custom_codec_decode_frame(void *ctx, const uint8_t *p_frame, uint32_t frame_len,
                                           uint8_t *p_pcm, uint32_t *p_pcm_len)
{
    custom_codec_context_t *decoder_ctx = (custom_codec_context_t *)ctx;
    
    if (!decoder_ctx || !p_frame || !p_pcm || !p_pcm_len) {
        return ESP_ERR_INVALID_ARG;
    }
    
    decoder_ctx->frames_decoded++;
    
    /* Log every 100th frame to avoid spam */
    if (decoder_ctx->frames_decoded % 100 == 0) {
        ESP_LOGI(CUSTOM_CODEC_TAG, "Frame #%lu: input=%lu bytes", 
                 decoder_ctx->frames_decoded, frame_len);
    }
    
    /* NO ACTUAL DECODING - set output to 0 to prevent audio playback */
    *p_pcm_len = 0;
    
    return ESP_OK;
}

/**
 * @brief Clean up decoder context
 */
static void custom_codec_deinit_ctx(void *ctx)
{
    custom_codec_context_t *decoder_ctx = (custom_codec_context_t *)ctx;
    
    if (decoder_ctx) {
        ESP_LOGI(CUSTOM_CODEC_TAG, "Deinitializing decoder (decoded %lu frames total)", 
                 decoder_ctx->frames_decoded);
        free(decoder_ctx);
    }
}

/* Custom codec plugin definition */
static const esp_a2d_codec_plugin_t custom_codec_plugin = {
    .codec_type = ESP_A2D_MCT_SBC,        // Using SBC type for this example
    .codec_name = "CustomNoDecoder",      // Human-readable name
    .bld_cap_cb = custom_codec_bld_cap,
    .decode_cb = custom_codec_decode_frame,
    .init_ctx_cb = custom_codec_init_ctx,
    .deinit_ctx_cb = custom_codec_deinit_ctx
};

#endif /* CONFIG_EXAMPLE_USE_CUSTOM_CODEC_PLUGIN */

/********************************
 * STATIC FUNCTION DECLARATIONS
 *******************************/

/* Device callback function */
static void bt_app_dev_cb(esp_bt_dev_cb_event_t event, esp_bt_dev_cb_param_t *param);

/* GAP callback function */
static void bt_app_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param);

/* callback function for A2DP sink */
static void bt_app_a2d_cb(esp_a2d_cb_event_t event, esp_a2d_cb_param_t *param);

#if CONFIG_EXAMPLE_A2DP_SINK_USE_EXTERNAL_CODEC == FALSE
/* callback function for A2DP sink audio data stream */
static void bt_app_a2d_data_cb(const uint8_t *data, uint32_t len);
#else
/* callback function for A2DP sink undecoded audio data */
static void bt_app_a2d_audio_data_cb(esp_a2d_conn_hdl_t conn_hdl, esp_a2d_audio_buff_t *audio_buf);
#endif

/* handler for bluetooth stack enabled events */
static void bt_av_hdl_stack_evt(uint16_t event, void *p_param);

/*******************************
 * STATIC FUNCTION DEFINITIONS
 ******************************/

static void bt_app_dev_cb(esp_bt_dev_cb_event_t event, esp_bt_dev_cb_param_t *param)
{
    bredr_app_dev_evt_def_hdl(event, param);
}

static void bt_app_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
    bredr_app_gap_evt_def_hdl(event, param);
}

static void bt_app_a2d_cb(esp_a2d_cb_event_t event, esp_a2d_cb_param_t *param)
{
    switch (event) {
    case ESP_A2D_PROF_STATE_EVT:
    case ESP_A2D_SNK_PSC_CFG_EVT:
    case ESP_A2D_SNK_SET_DELAY_VALUE_EVT:
    case ESP_A2D_SNK_GET_DELAY_VALUE_EVT: {
        bt_app_work_dispatch(bt_a2d_evt_def_hdl, event, param, sizeof(esp_a2d_cb_param_t), NULL);
        break;
    }
    case ESP_A2D_CONNECTION_STATE_EVT:
    case ESP_A2D_AUDIO_STATE_EVT:
    case ESP_A2D_AUDIO_CFG_EVT:
    case ESP_A2D_SEP_REG_STATE_EVT: {
#if CONFIG_EXAMPLE_A2DP_SINK_USE_EXTERNAL_CODEC == FALSE
        bt_app_work_dispatch(bt_a2d_evt_int_codec_hdl, event, param, sizeof(esp_a2d_cb_param_t), NULL);
#else
        bt_app_work_dispatch(bt_a2d_evt_ext_codec_hdl, event, param, sizeof(esp_a2d_cb_param_t), NULL);
#endif
        break;
    }
    default:
        ESP_LOGE(BT_AV_TAG, "Invalid A2DP event: %d", event);
        break;
    }
}

#if CONFIG_EXAMPLE_A2DP_SINK_USE_EXTERNAL_CODEC == FALSE
static void bt_app_a2d_data_cb(const uint8_t *data, uint32_t len)
{
    bt_a2d_data_hdl(data, len);
}
#else
static void bt_app_a2d_audio_data_cb(esp_a2d_conn_hdl_t conn_hdl, esp_a2d_audio_buff_t *audio_buf)
{
    bt_a2d_audio_data_hdl(conn_hdl, audio_buf);
}
#endif

static void bt_av_hdl_stack_evt(uint16_t event, void *p_param)
{
    ESP_LOGD(BT_AV_TAG, "%s event: %d", __func__, event);

    switch (event) {
    /* when do the stack up, this event comes */
    case BT_APP_EVT_STACK_UP: {
        esp_bt_gap_set_device_name(local_device_name);
        esp_bt_dev_register_callback(bt_app_dev_cb);
        esp_bt_gap_register_callback(bt_app_gap_cb);

#if CONFIG_EXAMPLE_USE_CUSTOM_CODEC_PLUGIN
        /* Register custom codec plugin (BEFORE esp_a2d_sink_init) */
        ESP_LOGI(BT_AV_TAG, "Registering custom codec plugin (no-decode example)");
        esp_err_t ret = esp_a2d_register_codec_plugin(&custom_codec_plugin);
        if (ret == ESP_OK) {
            ESP_LOGI(BT_AV_TAG, "Custom codec plugin registered successfully");
        } else {
            ESP_LOGE(BT_AV_TAG, "Failed to register custom codec plugin: 0x%x", ret);
        }
#endif

        esp_a2d_register_callback(&bt_app_a2d_cb);
        assert(esp_a2d_sink_init() == ESP_OK);

#if CONFIG_EXAMPLE_A2DP_SINK_USE_EXTERNAL_CODEC == FALSE
        esp_a2d_sink_register_data_callback(bt_app_a2d_data_cb);
#else
        esp_a2d_mcc_t mcc = {0};
        mcc.type = ESP_A2D_MCT_SBC;
        mcc.cie.sbc_info.samp_freq = ESP_A2D_SBC_CIE_SF_16K |
                                     ESP_A2D_SBC_CIE_SF_32K |
                                     ESP_A2D_SBC_CIE_SF_44K |
                                     ESP_A2D_SBC_CIE_SF_48K;
        mcc.cie.sbc_info.ch_mode = ESP_A2D_SBC_CIE_CH_MODE_MONO |
                                   ESP_A2D_SBC_CIE_CH_MODE_DUAL_CHANNEL |
                                   ESP_A2D_SBC_CIE_CH_MODE_STEREO |
                                   ESP_A2D_SBC_CIE_CH_MODE_JOINT_STEREO;
        mcc.cie.sbc_info.block_len = ESP_A2D_SBC_CIE_BLOCK_LEN_4 |
                                     ESP_A2D_SBC_CIE_BLOCK_LEN_8 |
                                     ESP_A2D_SBC_CIE_BLOCK_LEN_12 |
                                     ESP_A2D_SBC_CIE_BLOCK_LEN_16;
        mcc.cie.sbc_info.num_subbands = ESP_A2D_SBC_CIE_NUM_SUBBANDS_4 | ESP_A2D_SBC_CIE_NUM_SUBBANDS_8;
        mcc.cie.sbc_info.alloc_mthd = ESP_A2D_SBC_CIE_ALLOC_MTHD_SRN | ESP_A2D_SBC_CIE_ALLOC_MTHD_LOUDNESS;
        mcc.cie.sbc_info.max_bitpool = 250;
        mcc.cie.sbc_info.min_bitpool = 2;
        /* register stream end point, only support SBC currently */
        esp_a2d_sink_register_stream_endpoint(0, &mcc);
        esp_a2d_sink_register_audio_data_callback(bt_app_a2d_audio_data_cb);
#endif

        /* Get the default value of the delay value */
        esp_a2d_sink_get_delay_value();
        /* Get local device name */
        esp_bt_gap_get_device_name();

        /* set discoverable and connectable mode, wait to be connected */
        esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
        break;
    }
    /* others */
    default:
        ESP_LOGE(BT_AV_TAG, "%s unhandled event: %d", __func__, event);
        break;
    }
}

/*******************************
 * MAIN ENTRY POINT
 ******************************/

void app_main(void)
{
    ESP_ERROR_CHECK(bredr_app_common_init());

    bt_app_task_start_up();
    /* bluetooth device name, connection mode and profile set up */
    bt_app_work_dispatch(bt_av_hdl_stack_evt, BT_APP_EVT_STACK_UP, NULL, 0, NULL);
}
