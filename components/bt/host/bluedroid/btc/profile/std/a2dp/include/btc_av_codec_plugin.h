/*
 * SPDX-FileCopyrightText: 2024-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __BTC_AV_CODEC_PLUGIN_H__
#define __BTC_AV_CODEC_PLUGIN_H__

#include "esp_a2dp_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Internal codec plugin instance - manages decoder state per connection
 */
typedef struct {
    const esp_a2d_codec_plugin_t *plugin;  /*!< Pointer to registered plugin */
    void *decoder_ctx;                     /*!< Decoder context (codec-specific state) */
    uint8_t codec_type;                    /*!< Current active codec type */
    uint8_t is_active;                     /*!< Whether decoder is active */
} btc_codec_plugin_instance_t;

/**
 * @brief Initialize the codec plugin manager
 *
 * Sets up the built-in SBC codec as the default plugin.
 * Must be called during A2DP initialization.
 *
 * @return ESP_OK on success
 */
esp_err_t btc_av_codec_plugin_init(void);

/**
 * @brief Get codec plugin by type
 *
 * @param[in] codec_type The codec type to lookup
 *
 * @return Pointer to plugin, or NULL if not found
 */
const esp_a2d_codec_plugin_t *btc_av_codec_plugin_get(uint8_t codec_type);

/**
 * @brief Build codec capability bytes in A2DP protocol format
 *
 * Calls the plugin's capability builder callback.
 *
 * @param[in] codec_type The codec type
 * @param[in] mcc User-provided capabilities
 * @param[out] p_codec_info Output buffer for A2DP codec info bytes
 * @param[out] p_codec_info_len Length of codec info (set by callback)
 *
 * @return ESP_OK if successful
 */
esp_err_t btc_av_codec_bld_capability(
    uint8_t codec_type,
    const esp_a2d_mcc_t *mcc,
    uint8_t *p_codec_info,
    uint8_t *p_codec_info_len);

/**
 * @brief Initialize decoder context for a codec
 *
 * @param[in] codec_type The codec type
 * @param[in] mcc Negotiated codec configuration
 * @param[out] p_ctx Decoder context (codec-specific state)
 *
 * @return ESP_OK if successful
 */
esp_err_t btc_av_codec_init_decoder(
    uint8_t codec_type,
    const esp_a2d_mcc_t *mcc,
    void **p_ctx);

/**
 * @brief Deinitialize decoder context
 *
 * @param[in] codec_type The codec type
 * @param[in] ctx Decoder context to cleanup
 */
void btc_av_codec_deinit_decoder(uint8_t codec_type, void *ctx);

/**
 * @brief Decode one audio frame
 *
 * @param[in] codec_type The codec type
 * @param[in] ctx Decoder context
 * @param[in] p_frame Input encoded frame
 * @param[in] frame_len Input frame length in bytes
 * @param[out] p_pcm Output PCM buffer
 * @param[in,out] p_pcm_len As input: available buffer size; as output: decoded PCM size
 *
 * @return ESP_OK if successful
 */
esp_err_t btc_av_codec_decode_frame(
    uint8_t codec_type,
    void *ctx,
    const uint8_t *p_frame,
    uint32_t frame_len,
    uint8_t *p_pcm,
    uint32_t *p_pcm_len);

/**
 * @brief Check if codec type is supported
 *
 * @param[in] codec_type The codec type to check
 *
 * @return true if supported, false otherwise
 */
bool btc_av_codec_is_supported(uint8_t codec_type);

#ifdef __cplusplus
}
#endif

#endif /* __BTC_AV_CODEC_PLUGIN_H__ */
