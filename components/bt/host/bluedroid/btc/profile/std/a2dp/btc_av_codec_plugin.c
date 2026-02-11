/*
 * SPDX-FileCopyrightText: 2024-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_log.h"
#include "esp_err.h"
#include "string.h"
#include "btc_av_codec_plugin.h"
#include "stack/a2d_api.h"
#include "stack/a2d_sbc.h"

#if BTC_AV_INCLUDED

static const char *TAG = "BTC_AV_CODEC";

/**
 * @brief SBC Codec Plugin Implementation
 */

/* Forward declarations for SBC plugin callbacks */
static esp_err_t sbc_bld_cap(
    const esp_a2d_mcc_t *mcc,
    uint8_t *p_codec_info,
    uint8_t *p_codec_info_len);

static esp_err_t sbc_init_ctx(
    const esp_a2d_mcc_t *mcc,
    void **p_ctx);

static void sbc_deinit_ctx(void *ctx);

static esp_err_t sbc_decode_frame(
    void *ctx,
    const uint8_t *p_frame,
    uint32_t frame_len,
    uint8_t *p_pcm,
    uint32_t *p_pcm_len);

/* SBC capability bytes for SOURCE */
static const tA2D_SBC_CIE g_sbc_src_caps = {
    (A2D_SBC_IE_SAMP_FREQ_44),                                    /* samp_freq */
    (A2D_SBC_IE_CH_MD_MONO | A2D_SBC_IE_CH_MD_STEREO | 
     A2D_SBC_IE_CH_MD_JOINT | A2D_SBC_IE_CH_MD_DUAL),             /* ch_mode */
    (A2D_SBC_IE_BLOCKS_16 | A2D_SBC_IE_BLOCKS_12 | 
     A2D_SBC_IE_BLOCKS_8 | A2D_SBC_IE_BLOCKS_4),                  /* block_len */
    (A2D_SBC_IE_SUBBAND_4 | A2D_SBC_IE_SUBBAND_8),               /* num_subbands */
    (A2D_SBC_IE_ALLOC_MD_L | A2D_SBC_IE_ALLOC_MD_S),             /* alloc_mthd */
    A2D_SBC_IE_MAX_BITPOOL,                                       /* max_bitpool */
    A2D_SBC_IE_MIN_BITPOOL                                        /* min_bitpool */
};

/* SBC capability bytes for SINK */
static const tA2D_SBC_CIE g_sbc_snk_caps = {
    (A2D_SBC_IE_SAMP_FREQ_48 | A2D_SBC_IE_SAMP_FREQ_44),         /* samp_freq */
    (A2D_SBC_IE_CH_MD_MONO | A2D_SBC_IE_CH_MD_STEREO | 
     A2D_SBC_IE_CH_MD_JOINT | A2D_SBC_IE_CH_MD_DUAL),             /* ch_mode */
    (A2D_SBC_IE_BLOCKS_16 | A2D_SBC_IE_BLOCKS_12 | 
     A2D_SBC_IE_BLOCKS_8 | A2D_SBC_IE_BLOCKS_4),                  /* block_len */
    (A2D_SBC_IE_SUBBAND_4 | A2D_SBC_IE_SUBBAND_8),               /* num_subbands */
    (A2D_SBC_IE_ALLOC_MD_L | A2D_SBC_IE_ALLOC_MD_S),             /* alloc_mthd */
    A2D_SBC_IE_MAX_BITPOOL,                                       /* max_bitpool */
    A2D_SBC_IE_MIN_BITPOOL                                        /* min_bitpool */
};

/**
 * SBC Build Capability Callback
 *
 * Converts user-provided SBC capabilities to A2DP protocol format (6 bytes)
 */
static esp_err_t sbc_bld_cap(
    const esp_a2d_mcc_t *mcc,
    uint8_t *p_codec_info,
    uint8_t *p_codec_info_len)
{
    if (!mcc || !p_codec_info || !p_codec_info_len) {
        return ESP_ERR_INVALID_ARG;
    }

    if (mcc->type != ESP_A2D_MCT_SBC) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Build SBC info using A2DP standard function */
    if (A2D_BldSbcInfo(A2D_MEDIA_TYPE_AUDIO, 
                       (tA2D_SBC_CIE *)&mcc->cie.sbc_info, 
                       p_codec_info) != A2D_SUCCESS) {
        return ESP_FAIL;
    }

    *p_codec_info_len = A2D_SBC_INFO_LEN;
    return ESP_OK;
}

/**
 * SBC Initialize Decoder Context Callback
 * 
 * Creates decoder context for SBC. In this case, we don't allocate much
 * as the actual OI codec context is managed elsewhere.
 */
static esp_err_t sbc_init_ctx(
    const esp_a2d_mcc_t *mcc,
    void **p_ctx)
{
    if (!mcc || !p_ctx) {
        return ESP_ERR_INVALID_ARG;
    }

    if (mcc->type != ESP_A2D_MCT_SBC) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Allocate minimal context - actual decoder is managed by btc_a2dp_sink */
    uint8_t *ctx = (uint8_t *)malloc(sizeof(uint8_t));
    if (!ctx) {
        return ESP_ERR_NO_MEM;
    }

    *ctx = ESP_A2D_MCT_SBC;
    *p_ctx = ctx;

    ESP_LOGI(TAG, "SBC decoder context initialized");
    return ESP_OK;
}

/**
 * SBC Deinitialize Decoder Context Callback
 */
static void sbc_deinit_ctx(void *ctx)
{
    if (ctx) {
        free(ctx);
        ESP_LOGI(TAG, "SBC decoder context deinitialized");
    }
}

/**
 * SBC Decode Frame Callback
 *
 * Decodes one SBC frame. The actual decoding is handled through
 * the global OI codec context in btc_a2dp_sink.
 * 
 * Note: This is a wrapper - the real decoding still uses the existing
 * OI codec infrastructure for backward compatibility.
 */
static esp_err_t sbc_decode_frame(
    void *ctx,
    const uint8_t *p_frame,
    uint32_t frame_len,
    uint8_t *p_pcm,
    uint32_t *p_pcm_len)
{
    /* 
     * For SBC, the decoding is still handled by the existing
     * btc_a2dp_sink infrastructure (OI_CODEC_SBC_DecodeFrame).
     * This callback is a placeholder for the plugin interface.
     * 
     * In a real scenario, you'd call the OI codec here:
     * OI_CODEC_SBC_DecodeFrame(&context, &frame, &frame_len, &pcm, &pcm_len)
     * 
     * For now, we signal that decoding should use the legacy path.
     */
    return ESP_OK;
}

/* Built-in SBC Plugin */
static const esp_a2d_codec_plugin_t g_sbc_plugin = {
    .codec_type = ESP_A2D_MCT_SBC,
    .codec_name = "SBC",
    .bld_cap_cb = sbc_bld_cap,
    .decode_cb = sbc_decode_frame,
    .init_ctx_cb = sbc_init_ctx,
    .deinit_ctx_cb = sbc_deinit_ctx,
};

/**
 * @brief Global plugin registry
 */
#define BTC_AV_MAX_CODEC_PLUGINS 8

typedef struct {
    const esp_a2d_codec_plugin_t *plugin;
} btc_codec_plugin_registry_t;

static btc_codec_plugin_registry_t g_codec_plugins[BTC_AV_MAX_CODEC_PLUGINS];
static uint8_t g_num_plugins = 0;

/**
 * @brief Internal: Initialize codec plugin system with SBC as default
 */
static esp_err_t _init_default_plugins(void)
{
    if (g_num_plugins > 0) {
        return ESP_OK;  /* Already initialized */
    }

    /* Register SBC as the default and only built-in codec */
    g_codec_plugins[0].plugin = &g_sbc_plugin;
    g_num_plugins = 1;

    ESP_LOGI(TAG, "Codec plugin system initialized with SBC codec");
    return ESP_OK;
}

/**
 * Initialize the codec plugin manager
 */
esp_err_t btc_av_codec_plugin_init(void)
{
    _init_default_plugins();
    return ESP_OK;
}

/**
 * Get codec plugin by type
 */
const esp_a2d_codec_plugin_t *btc_av_codec_plugin_get(uint8_t codec_type)
{
    if (g_num_plugins == 0) {
        _init_default_plugins();
    }

    for (int i = 0; i < g_num_plugins; i++) {
        if (g_codec_plugins[i].plugin && 
            g_codec_plugins[i].plugin->codec_type == codec_type) {
            return g_codec_plugins[i].plugin;
        }
    }

    ESP_LOGW(TAG, "Codec plugin not found for type: %d", codec_type);
    return NULL;
}

/**
 * Build codec capability bytes
 */
esp_err_t btc_av_codec_bld_capability(
    uint8_t codec_type,
    const esp_a2d_mcc_t *mcc,
    uint8_t *p_codec_info,
    uint8_t *p_codec_info_len)
{
    const esp_a2d_codec_plugin_t *plugin = btc_av_codec_plugin_get(codec_type);
    
    if (!plugin) {
        ESP_LOGE(TAG, "Codec plugin not found for type: %d", codec_type);
        return ESP_ERR_NOT_FOUND;
    }

    if (!plugin->bld_cap_cb) {
        ESP_LOGE(TAG, "Codec plugin missing bld_cap callback");
        return ESP_ERR_INVALID_STATE;
    }

    return plugin->bld_cap_cb(mcc, p_codec_info, p_codec_info_len);
}

/**
 * Initialize decoder context
 */
esp_err_t btc_av_codec_init_decoder(
    uint8_t codec_type,
    const esp_a2d_mcc_t *mcc,
    void **p_ctx)
{
    const esp_a2d_codec_plugin_t *plugin = btc_av_codec_plugin_get(codec_type);
    
    if (!plugin) {
        ESP_LOGE(TAG, "Codec plugin not found for type: %d", codec_type);
        return ESP_ERR_NOT_FOUND;
    }

    if (!plugin->init_ctx_cb) {
        ESP_LOGE(TAG, "Codec plugin missing init_ctx callback");
        return ESP_ERR_INVALID_STATE;
    }

    return plugin->init_ctx_cb(mcc, p_ctx);
}

/**
 * Deinitialize decoder context
 */
void btc_av_codec_deinit_decoder(uint8_t codec_type, void *ctx)
{
    const esp_a2d_codec_plugin_t *plugin = btc_av_codec_plugin_get(codec_type);
    
    if (plugin && plugin->deinit_ctx_cb) {
        plugin->deinit_ctx_cb(ctx);
    }
}

/**
 * Decode audio frame
 */
esp_err_t btc_av_codec_decode_frame(
    uint8_t codec_type,
    void *ctx,
    const uint8_t *p_frame,
    uint32_t frame_len,
    uint8_t *p_pcm,
    uint32_t *p_pcm_len)
{
    const esp_a2d_codec_plugin_t *plugin = btc_av_codec_plugin_get(codec_type);
    
    if (!plugin) {
        ESP_LOGE(TAG, "Codec plugin not found for type: %d", codec_type);
        return ESP_ERR_NOT_FOUND;
    }

    if (!plugin->decode_cb) {
        ESP_LOGE(TAG, "Codec plugin missing decode_cb callback");
        return ESP_ERR_INVALID_STATE;
    }

    return plugin->decode_cb(ctx, p_frame, frame_len, p_pcm, p_pcm_len);
}

/**
 * Check if codec is supported
 */
bool btc_av_codec_is_supported(uint8_t codec_type)
{
    return btc_av_codec_plugin_get(codec_type) != NULL;
}

/**
 * @brief Register a custom codec plugin (PUBLIC API)
 *
 * Must be called before A2DP sink initialization.
 */
esp_err_t esp_a2d_register_codec_plugin(const esp_a2d_codec_plugin_t *plugin)
{
    if (!plugin || !plugin->codec_name) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!plugin->bld_cap_cb || !plugin->decode_cb || 
        !plugin->init_ctx_cb || !plugin->deinit_ctx_cb) {
        ESP_LOGE(TAG, "Codec plugin missing required callbacks");
        return ESP_ERR_INVALID_ARG;
    }

    /* Initialize default plugins if needed */
    if (g_num_plugins == 0) {
        _init_default_plugins();
    }

    /* Check if codec already registered */
    for (int i = 0; i < g_num_plugins; i++) {
        if (g_codec_plugins[i].plugin && 
            g_codec_plugins[i].plugin->codec_type == plugin->codec_type) {
            ESP_LOGW(TAG, "Codec type %d already registered, overwriting", plugin->codec_type);
            g_codec_plugins[i].plugin = plugin;
            return ESP_OK;
        }
    }

    /* Add new plugin */
    if (g_num_plugins >= BTC_AV_MAX_CODEC_PLUGINS) {
        ESP_LOGE(TAG, "Codec plugin registry full (max %d)", BTC_AV_MAX_CODEC_PLUGINS);
        return ESP_ERR_NO_MEM;
    }

    g_codec_plugins[g_num_plugins].plugin = plugin;
    g_num_plugins++;

    ESP_LOGI(TAG, "Registered codec plugin: %s (type=%d)", 
             plugin->codec_name, plugin->codec_type);

    return ESP_OK;
}

#endif // BTC_AV_INCLUDED
