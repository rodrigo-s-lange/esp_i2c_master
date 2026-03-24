# AT Commands

## Visible help anchor

- `AT+I2C?`

## Operational commands

- `AT+I2C=CFG,<port>,<sda>,<scl>,<hz>`
- `AT+I2C=SCAN`
- `AT+I2C=WR,<addr>,<byte1>[,<byte2>...]`
- `AT+I2C=RD,<addr>,<len>`
- `AT+I2C=REGWR,<addr>,<reg>,<byte1>[,<byte2>...]`
- `AT+I2C=REGRD,<addr>,<reg>,<len>`

## Notes

- `addr`, `reg`, and payload bytes accept decimal or `0x`-prefixed values
- `len` range is `1..32`
- `RD` performs a raw read from the addressed device
- `REGRD` writes the register index first, then reads back the requested length
- AT output returns compact hex bytes for quick inspection

## Real examples

### Scan the bus

```text
AT+ESP=I2C_MASTER,8,9,400000
AT+I2C=SCAN
```

### BMP280 chip ID and control register

```text
AT+I2C=REGRD,0x76,0xD0,1
AT+I2C=REGRD,0x76,0xF4,1
AT+I2C=REGWR,0x76,0xF4,0x27
AT+I2C=REGRD,0x76,0xF4,1
AT+I2C=REGRD,0x76,0xF7,6
```

### SI7021 raw command + read flow

```text
AT+I2C=REGRD,0x40,0xE7,1
AT+I2C=WR,0x40,0xE3
AT+I2C=RD,0x40,2
AT+I2C=WR,0x40,0xE5
AT+I2C=RD,0x40,2
```
