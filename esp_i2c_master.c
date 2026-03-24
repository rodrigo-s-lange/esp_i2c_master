#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_at.h"
#include "esp_log.h"

#include "esp_i2c_master.h"
#include "esp_pins.h"

static const char *TAG = "esp_i2c_master";

#define I2C_MASTER_DEFAULT_PORT      0
#define I2C_MASTER_DEFAULT_SCAN_MS   20
#define I2C_MASTER_DEFAULT_XFER_MS   50
#define I2C_MASTER_AT_MAX_BYTES      32U

static bool s_initialized = false;
static bool s_log_enabled = false;
static bool s_at_enabled = false;
static bool s_configured = false;
static bool s_pins_release_handler_registered = false;
static esp_i2c_master_config_t s_config = {0};
static i2c_master_bus_handle_t s_bus = NULL;

#define I2C_MASTER_LOGI(...) do { if (s_log_enabled) ESP_LOGI(TAG, __VA_ARGS__); } while (0)
#define I2C_MASTER_LOGW(...) do { if (s_log_enabled) ESP_LOGW(TAG, __VA_ARGS__); } while (0)

static esp_err_t register_at_commands(void);
static void unregister_at_commands(void);
static void handle_at_i2c_query(const char *param);
static void handle_at_i2c(const char *param);

static char *trim_ws(char *s)
{
    if (s == NULL) return NULL;
    while (*s != '\0' && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) {
        s[n - 1] = '\0';
        n--;
    }
    return s;
}

static bool ci_equals(const char *a, const char *b)
{
    if (a == NULL || b == NULL) return false;
    while (*a != '\0' && *b != '\0') {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool parse_u32(const char *text, uint32_t *out_value)
{
    if (text == NULL || out_value == NULL) return false;
    char *end = NULL;
    unsigned long value = strtoul(text, &end, 0);
    if (end == text || *end != '\0') return false;
    if (value > UINT32_MAX) return false;
    *out_value = (uint32_t)value;
    return true;
}

static bool parse_byte(const char *text, uint8_t *out_value)
{
    uint32_t value = 0;
    if (!parse_u32(text, &value) || value > 0xFFU) return false;
    *out_value = (uint8_t)value;
    return true;
}

static bool parse_address(const char *text, uint8_t *out_address)
{
    uint32_t address = 0;
    if (!parse_u32(text, &address) || address < 0x03U || address > 0x77U) return false;
    *out_address = (uint8_t)address;
    return true;
}

static bool parse_length(const char *text, size_t *out_len)
{
    uint32_t value = 0;
    if (!parse_u32(text, &value) || value == 0U || value > I2C_MASTER_AT_MAX_BYTES) return false;
    *out_len = (size_t)value;
    return true;
}

static void release_pins(void)
{
    if (!esp_pins_is_initialized()) return;
    if (s_config.sda_gpio_num >= 0) {
        (void)esp_pins_release_owner((uint8_t)s_config.sda_gpio_num, ESP_PINS_OWNER_I2C);
    }
    if (s_config.scl_gpio_num >= 0 && s_config.scl_gpio_num != s_config.sda_gpio_num) {
        (void)esp_pins_release_owner((uint8_t)s_config.scl_gpio_num, ESP_PINS_OWNER_I2C);
    }
}

static esp_err_t claim_pins(const esp_i2c_master_config_t *config)
{
    if (!esp_pins_is_initialized()) return ESP_OK;

    esp_err_t err = esp_pins_claim_owner_ex((uint8_t)config->sda_gpio_num, ESP_PINS_OWNER_I2C, "I2C_MASTER SDA");
    if (err != ESP_OK) return err;

    err = esp_pins_claim_owner_ex((uint8_t)config->scl_gpio_num, ESP_PINS_OWNER_I2C, "I2C_MASTER SCL");
    if (err != ESP_OK) {
        (void)esp_pins_release_owner((uint8_t)config->sda_gpio_num, ESP_PINS_OWNER_I2C);
        return err;
    }
    return ESP_OK;
}

static void release_bus(void)
{
    if (s_bus != NULL) {
        (void)i2c_del_master_bus(s_bus);
        s_bus = NULL;
    }
    release_pins();
    s_configured = false;
    s_config = (esp_i2c_master_config_t){0};
}

static esp_err_t i2c_owner_release_by_pin(uint8_t pin)
{
    if (!s_configured) return ESP_OK;
    if (pin != (uint8_t)s_config.sda_gpio_num && pin != (uint8_t)s_config.scl_gpio_num) return ESP_ERR_INVALID_ARG;
    I2C_MASTER_LOGW("releasing configured bus because gpio %u was requested by another owner", (unsigned)pin);
    release_bus();
    return ESP_OK;
}

static esp_err_t ensure_release_handler(void)
{
    if (!esp_pins_is_initialized()) return ESP_OK;
    if (s_pins_release_handler_registered) return ESP_OK;

    esp_err_t err = esp_pins_set_owner_release_handler(ESP_PINS_OWNER_I2C, i2c_owner_release_by_pin);
    if (err == ESP_OK) {
        s_pins_release_handler_registered = true;
    }
    return err;
}

static void clear_release_handler(void)
{
    if (!s_pins_release_handler_registered) return;
    if (esp_pins_is_initialized()) {
        (void)esp_pins_set_owner_release_handler(ESP_PINS_OWNER_I2C, NULL);
    }
    s_pins_release_handler_registered = false;
}

static esp_err_t create_device(uint8_t address, i2c_master_dev_handle_t *out_dev)
{
    if (out_dev == NULL) return ESP_ERR_INVALID_ARG;
    if (!esp_i2c_master_is_configured()) return ESP_ERR_INVALID_STATE;
    if (address < 0x03U || address > 0x77U) return ESP_ERR_INVALID_ARG;

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = s_config.clock_hz,
    };
    return i2c_master_bus_add_device(s_bus, &dev_cfg, out_dev);
}

static esp_err_t with_device(uint8_t address, esp_err_t (*fn)(i2c_master_dev_handle_t dev, void *ctx), void *ctx)
{
    if (fn == NULL) return ESP_ERR_INVALID_ARG;
    i2c_master_dev_handle_t dev = NULL;
    esp_err_t err = create_device(address, &dev);
    if (err != ESP_OK) return err;
    esp_err_t op_err = fn(dev, ctx);
    (void)i2c_master_bus_rm_device(dev);
    return op_err;
}

typedef struct {
    const uint8_t *tx;
    size_t tx_len;
    uint8_t *rx;
    size_t rx_len;
} i2c_xfer_ctx_t;

static esp_err_t do_write(i2c_master_dev_handle_t dev, void *ctx)
{
    i2c_xfer_ctx_t *xfer = (i2c_xfer_ctx_t *)ctx;
    return i2c_master_transmit(dev, xfer->tx, xfer->tx_len, I2C_MASTER_DEFAULT_XFER_MS);
}

static esp_err_t do_read(i2c_master_dev_handle_t dev, void *ctx)
{
    i2c_xfer_ctx_t *xfer = (i2c_xfer_ctx_t *)ctx;
    return i2c_master_receive(dev, xfer->rx, xfer->rx_len, I2C_MASTER_DEFAULT_XFER_MS);
}

static esp_err_t do_write_then_read(i2c_master_dev_handle_t dev, void *ctx)
{
    i2c_xfer_ctx_t *xfer = (i2c_xfer_ctx_t *)ctx;
    return i2c_master_transmit_receive(dev,
                                       xfer->tx,
                                       xfer->tx_len,
                                       xfer->rx,
                                       xfer->rx_len,
                                       I2C_MASTER_DEFAULT_XFER_MS);
}

static const char *describe_i2c_error(esp_err_t err)
{
    switch (err) {
        case ESP_OK:
            return "OK";
        case ESP_ERR_INVALID_ARG:
            return "invalid parameter";
        case ESP_ERR_INVALID_STATE:
            return "bus not configured";
        case ESP_ERR_INVALID_RESPONSE:
            return "device did not acknowledge or returned an invalid response";
        case ESP_ERR_TIMEOUT:
            return "transfer timed out";
        case ESP_ERR_NOT_FOUND:
            return "device not found";
        case ESP_ERR_NOT_SUPPORTED:
            return "operation not supported in current state";
        default:
            return esp_err_to_name(err);
    }
}

static void print_hex_bytes(const char *title, const uint8_t *data, size_t data_len)
{
    char line[(I2C_MASTER_AT_MAX_BYTES * 3U) + 1U];
    size_t pos = 0U;

    AT(C "%s (%u byte%s):", title, (unsigned)data_len, (data_len == 1U) ? "" : "s");
    for (size_t i = 0; i < data_len; i++) {
        if (pos < sizeof(line)) {
            int written = snprintf(&line[pos], sizeof(line) - pos, (i == 0U) ? "%02X" : " %02X", data[i]);
            if (written > 0) {
                pos += (size_t)written;
                if (pos >= sizeof(line)) {
                    pos = sizeof(line) - 1U;
                }
            }
        }
    }
    line[pos] = '\0';
    AT(C "  Hex: %s", line);
}

esp_err_t esp_i2c_master_init(bool log_enabled, bool at_enabled)
{
    if (s_initialized) return ESP_ERR_INVALID_STATE;
    if (at_enabled && !esp_at_is_initialized()) return ESP_ERR_INVALID_STATE;

    s_log_enabled = log_enabled;
    s_at_enabled = at_enabled;

    esp_err_t err = ensure_release_handler();
    if (err != ESP_OK) {
        s_log_enabled = false;
        s_at_enabled = false;
        return err;
    }

    s_initialized = true;

    if (s_at_enabled) {
        err = register_at_commands();
        if (err != ESP_OK) {
            clear_release_handler();
            s_initialized = false;
            s_log_enabled = false;
            s_at_enabled = false;
            return err;
        }
    }

    I2C_MASTER_LOGI("initialized (AT=%s)", s_at_enabled ? "on" : "off");
    return ESP_OK;
}

esp_err_t esp_i2c_master_deinit(void)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;

    unregister_at_commands();
    release_bus();
    clear_release_handler();
    s_initialized = false;
    s_log_enabled = false;
    s_at_enabled = false;
    return ESP_OK;
}

bool esp_i2c_master_is_initialized(void)
{
    return s_initialized;
}

bool esp_i2c_master_is_configured(void)
{
    return s_initialized && s_configured && (s_bus != NULL);
}

esp_err_t esp_i2c_master_get_config(esp_i2c_master_config_t *out_config)
{
    if (out_config == NULL) return ESP_ERR_INVALID_ARG;
    if (!esp_i2c_master_is_configured()) return ESP_ERR_INVALID_STATE;
    *out_config = s_config;
    return ESP_OK;
}

esp_err_t esp_i2c_master_get_bus_handle(i2c_master_bus_handle_t *out_bus)
{
    if (out_bus == NULL) return ESP_ERR_INVALID_ARG;
    if (!esp_i2c_master_is_configured()) return ESP_ERR_INVALID_STATE;
    *out_bus = s_bus;
    return ESP_OK;
}

esp_err_t esp_i2c_master_configure(const esp_i2c_master_config_t *config)
{
    if (!s_initialized) return ESP_ERR_INVALID_STATE;
    if (config == NULL ||
        config->port_num < 0 ||
        config->sda_gpio_num < 0 ||
        config->scl_gpio_num < 0 ||
        config->sda_gpio_num == config->scl_gpio_num ||
        config->clock_hz == 0U) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ensure_release_handler();
    if (err != ESP_OK) return err;

    release_bus();

    err = claim_pins(config);
    if (err != ESP_OK) {
        return err;
    }

    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = config->port_num,
        .sda_io_num = config->sda_gpio_num,
        .scl_io_num = config->scl_gpio_num,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        release_pins();
        return err;
    }

    s_config = *config;
    s_configured = true;
    I2C_MASTER_LOGI("configured port=%d sda=%d scl=%d hz=%u",
                    s_config.port_num,
                    s_config.sda_gpio_num,
                    s_config.scl_gpio_num,
                    (unsigned)s_config.clock_hz);
    return ESP_OK;
}

esp_err_t esp_i2c_master_scan(uint8_t *addresses, size_t max_addresses, size_t *out_count)
{
    if (!s_initialized || !s_configured || s_bus == NULL) return ESP_ERR_INVALID_STATE;
    if (out_count == NULL) return ESP_ERR_INVALID_ARG;
    if (addresses == NULL && max_addresses > 0U) return ESP_ERR_INVALID_ARG;

    size_t found = 0;
    for (uint16_t addr = 0x03; addr <= 0x77; ++addr) {
        esp_err_t err = i2c_master_probe(s_bus, addr, I2C_MASTER_DEFAULT_SCAN_MS);
        if (err == ESP_OK) {
            if (found < max_addresses) {
                addresses[found] = (uint8_t)addr;
            }
            found++;
        }
    }

    if (found > max_addresses) {
        *out_count = max_addresses;
        I2C_MASTER_LOGI("scan found %u device(s), truncated to %u", (unsigned)found, (unsigned)max_addresses);
        return ESP_ERR_NO_MEM;
    }

    *out_count = found;
    I2C_MASTER_LOGI("scan found %u device(s)", (unsigned)found);
    return ESP_OK;
}

esp_err_t esp_i2c_master_write(uint8_t address, const uint8_t *data, size_t data_len)
{
    if (data == NULL || data_len == 0U) return ESP_ERR_INVALID_ARG;
    i2c_xfer_ctx_t xfer = { .tx = data, .tx_len = data_len, .rx = NULL, .rx_len = 0U };
    return with_device(address, do_write, &xfer);
}

esp_err_t esp_i2c_master_read(uint8_t address, uint8_t *data, size_t data_len)
{
    if (data == NULL || data_len == 0U) return ESP_ERR_INVALID_ARG;
    i2c_xfer_ctx_t xfer = { .tx = NULL, .tx_len = 0U, .rx = data, .rx_len = data_len };
    return with_device(address, do_read, &xfer);
}

esp_err_t esp_i2c_master_write_register(uint8_t address, uint8_t reg, const uint8_t *data, size_t data_len)
{
    if (data == NULL || data_len == 0U) return ESP_ERR_INVALID_ARG;
    if (data_len > (I2C_MASTER_AT_MAX_BYTES - 1U)) return ESP_ERR_INVALID_SIZE;

    uint8_t buffer[I2C_MASTER_AT_MAX_BYTES] = {0};
    buffer[0] = reg;
    memcpy(&buffer[1], data, data_len);
    return esp_i2c_master_write(address, buffer, data_len + 1U);
}

esp_err_t esp_i2c_master_read_register(uint8_t address, uint8_t reg, uint8_t *data, size_t data_len)
{
    if (data == NULL || data_len == 0U) return ESP_ERR_INVALID_ARG;
    i2c_xfer_ctx_t xfer = { .tx = &reg, .tx_len = 1U, .rx = data, .rx_len = data_len };
    return with_device(address, do_write_then_read, &xfer);
}

static esp_err_t register_at_commands(void)
{
    esp_err_t err = esp_at_register_cmd_example("AT+I2C?", handle_at_i2c_query, "AT+I2C?");
    if (err != ESP_OK) return err;
    err = esp_at_register_cmd_example("AT+I2C", handle_at_i2c, "AT+I2C=CFG,0,8,9,400000");
    if (err != ESP_OK) {
        (void)esp_at_unregister_cmd("AT+I2C?");
        return err;
    }
    err = esp_at_set_help_visible("AT+I2C", false);
    if (err != ESP_OK) {
        (void)esp_at_unregister_cmd("AT+I2C");
        (void)esp_at_unregister_cmd("AT+I2C?");
        return err;
    }
    return ESP_OK;
}

static void unregister_at_commands(void)
{
    if (!s_at_enabled) return;
    (void)esp_at_unregister_cmd("AT+I2C?");
    (void)esp_at_unregister_cmd("AT+I2C");
}

static void handle_at_i2c_query(const char *param)
{
    (void)param;
    AT(C "I2C Master:");
    AT(C "  Init       : %s", s_initialized ? G "TRUE" W : R "FALSE" W);
    AT(C "  Configured : %s", s_configured ? G "TRUE" W : R "FALSE" W);
    if (s_configured) {
        AT(C "  Port       : %d", s_config.port_num);
        AT(C "  SDA        : %d", s_config.sda_gpio_num);
        AT(C "  SCL        : %d", s_config.scl_gpio_num);
        AT(C "  Clock      : %u Hz", (unsigned)s_config.clock_hz);
    }
    AT(C "Usage:");
    AT(C "  AT+I2C=CFG,<port>,<sda>,<scl>,<hz>");
    AT(C "  AT+I2C=SCAN");
    AT(C "  AT+I2C=WR,<addr>,<byte1>[,<byte2>...]");
    AT(C "  AT+I2C=RD,<addr>,<len>");
    AT(C "  AT+I2C=REGWR,<addr>,<reg>,<byte1>[,<byte2>...]");
    AT(C "  AT+I2C=REGRD,<addr>,<reg>,<len>");
    AT(C "Notes:");
    AT(C "  addr/reg/bytes accept decimal or 0x-prefixed values");
    AT(C "  len range: 1..%u byte(s)", (unsigned)I2C_MASTER_AT_MAX_BYTES);
    AT(C "Examples:");
    AT(C "  AT+I2C=SCAN");
    AT(C "  AT+I2C=REGRD,0x76,0xD0,1");
    AT(C "  AT+I2C=REGWR,0x76,0xF4,0x27");
    AT(C "  AT+I2C=WR,0x40,0xE3");
    AT(C "  AT+I2C=RD,0x40,2");
}

static void handle_at_i2c(const char *param)
{
    if (param == NULL || param[0] == '\0') {
        AT(R "ERROR: use AT+I2C? for syntax");
        return;
    }

    char work[256];
    if (strlen(param) >= sizeof(work)) {
        AT(R "ERROR: command too long");
        return;
    }
    strncpy(work, param, sizeof(work) - 1U);
    work[sizeof(work) - 1U] = '\0';

    char *tokens[40] = {0};
    int token_count = 0;
    char *ctx = NULL;
    char *tok = strtok_r(work, ",", &ctx);
    while (tok != NULL && token_count < (int)(sizeof(tokens) / sizeof(tokens[0]))) {
        tokens[token_count++] = trim_ws(tok);
        tok = strtok_r(NULL, ",", &ctx);
    }

    if (token_count == 1 && ci_equals(tokens[0], "SCAN")) {
        uint8_t addresses[32];
        size_t found = 0;
        esp_err_t err = esp_i2c_master_scan(addresses, sizeof(addresses), &found);
        if (err != ESP_OK && err != ESP_ERR_NO_MEM) {
            AT(R "ERROR: scan failed: %s", describe_i2c_error(err));
            return;
        }
        AT(C "I2C scan:");
        AT(C "  Found: %u", (unsigned)found);
        for (size_t i = 0; i < found; ++i) {
            AT(C "  - 0x%02X", addresses[i]);
        }
        if (err == ESP_ERR_NO_MEM) {
            AT(Y "WARNING: truncated list");
        }
        return;
    }

    if (token_count == 5 && ci_equals(tokens[0], "CFG")) {
        uint32_t port = 0;
        uint32_t sda = 0;
        uint32_t scl = 0;
        uint32_t hz = 0;
        if (!parse_u32(tokens[1], &port) || !parse_u32(tokens[2], &sda) || !parse_u32(tokens[3], &scl) || !parse_u32(tokens[4], &hz)) {
            AT(R "ERROR: invalid parameter");
            return;
        }
        esp_i2c_master_config_t cfg = {
            .port_num = (int)port,
            .sda_gpio_num = (int)sda,
            .scl_gpio_num = (int)scl,
            .clock_hz = hz,
        };
        esp_err_t err = esp_i2c_master_configure(&cfg);
        if (err != ESP_OK) {
            AT(R "ERROR: bus configuration failed: %s", describe_i2c_error(err));
            return;
        }
        AT(G "OK");
        return;
    }

    if (token_count >= 3 && ci_equals(tokens[0], "WR")) {
        uint8_t address = 0;
        uint8_t bytes[I2C_MASTER_AT_MAX_BYTES] = {0};
        if (!parse_address(tokens[1], &address)) {
            AT(R "ERROR: invalid address");
            return;
        }
        size_t byte_count = (size_t)(token_count - 2);
        if (byte_count == 0U || byte_count > I2C_MASTER_AT_MAX_BYTES) {
            AT(R "ERROR: invalid write length");
            return;
        }
        for (size_t i = 0; i < byte_count; i++) {
            if (!parse_byte(tokens[(int)i + 2], &bytes[i])) {
                AT(R "ERROR: invalid byte");
                return;
            }
        }
        esp_err_t err = esp_i2c_master_write(address, bytes, byte_count);
        if (err != ESP_OK) {
            AT(R "ERROR: raw write failed: %s", describe_i2c_error(err));
            return;
        }
        AT(G "OK");
        return;
    }

    if (token_count == 3 && ci_equals(tokens[0], "RD")) {
        uint8_t address = 0;
        size_t data_len = 0;
        uint8_t bytes[I2C_MASTER_AT_MAX_BYTES] = {0};
        if (!parse_address(tokens[1], &address)) {
            AT(R "ERROR: invalid address");
            return;
        }
        if (!parse_length(tokens[2], &data_len)) {
            AT(R "ERROR: invalid read length");
            return;
        }
        esp_err_t err = esp_i2c_master_read(address, bytes, data_len);
        if (err != ESP_OK) {
            AT(R "ERROR: raw read failed: %s", describe_i2c_error(err));
            return;
        }
        print_hex_bytes("I2C read", bytes, data_len);
        return;
    }

    if (token_count >= 4 && ci_equals(tokens[0], "REGWR")) {
        uint8_t address = 0;
        uint8_t reg = 0;
        uint8_t bytes[I2C_MASTER_AT_MAX_BYTES - 1U] = {0};
        if (!parse_address(tokens[1], &address)) {
            AT(R "ERROR: invalid address");
            return;
        }
        if (!parse_byte(tokens[2], &reg)) {
            AT(R "ERROR: invalid register");
            return;
        }
        size_t byte_count = (size_t)(token_count - 3);
        if (byte_count == 0U || byte_count > (I2C_MASTER_AT_MAX_BYTES - 1U)) {
            AT(R "ERROR: invalid write length");
            return;
        }
        for (size_t i = 0; i < byte_count; i++) {
            if (!parse_byte(tokens[(int)i + 3], &bytes[i])) {
                AT(R "ERROR: invalid byte");
                return;
            }
        }
        esp_err_t err = esp_i2c_master_write_register(address, reg, bytes, byte_count);
        if (err != ESP_OK) {
            AT(R "ERROR: register write failed: %s", describe_i2c_error(err));
            return;
        }
        AT(G "OK");
        return;
    }

    if (token_count == 4 && ci_equals(tokens[0], "REGRD")) {
        uint8_t address = 0;
        uint8_t reg = 0;
        size_t data_len = 0;
        uint8_t bytes[I2C_MASTER_AT_MAX_BYTES] = {0};
        if (!parse_address(tokens[1], &address)) {
            AT(R "ERROR: invalid address");
            return;
        }
        if (!parse_byte(tokens[2], &reg)) {
            AT(R "ERROR: invalid register");
            return;
        }
        if (!parse_length(tokens[3], &data_len)) {
            AT(R "ERROR: invalid read length");
            return;
        }
        esp_err_t err = esp_i2c_master_read_register(address, reg, bytes, data_len);
        if (err != ESP_OK) {
            AT(R "ERROR: register read failed: %s", describe_i2c_error(err));
            return;
        }
        print_hex_bytes("I2C register read", bytes, data_len);
        return;
    }

    AT(R "ERROR: use AT+I2C? for syntax");
}
