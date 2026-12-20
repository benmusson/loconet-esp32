#include <stdio.h>
#include <string.h>

#include "loconet.h"
#include "loconet_message.h"

LocoNetMessageRaw loconet_message_raw_start(void) {
    LocoNetMessageRaw raw = {
        .data = {0},
        .size = 0,
        .checksum = 0xFF
    };
    return raw;
}

LocoNetIOBufferStatus loconet_message_raw_add(LocoNetMessageRaw *unfinished, uint8_t new_byte) {

    if (unfinished->size < LOCONET_IO_BUFFER_SIZE)
    {
        unfinished->data[unfinished->size] = new_byte;
        unfinished->checksum ^= new_byte;
        unfinished->size++;
        return LOCONET_BUFFER_GOOD;
    } else
    {
        return LOCONET_BUFFER_FULL;
    }
}

LocoNetMessageRaw loconet_message_raw_end(LocoNetMessageRaw *unfinished) {
    return *unfinished;
}

LocoNetChecksumStatus loconet_message_raw_verify_checksum(const LocoNetMessageRaw *unfinished) {
    if (unfinished->checksum == 0x00) {
        return LOCONET_CHECKSUM_GOOD;
    }
    else {
        return LOCONET_CHECKSUM_BAD;
    }
}

char *loconet_opcode_to_string(uint8_t opcode) {
    switch (opcode) {
        case (LOCONET_OPC_SW_REQ): {
            return "Switch Request";
            break;
        }
        case (LOCONET_OPC_SW_STATE): {
            return "Switch Request State";
            break;
        }
        default: {
            return "Unknown";
        }
    };
}


LocoNetMessageLongAck loconet_message_long_ack_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageLongAck) {
        .opcode = raw->data[1] | 0b10000000,
        .response = raw->data[2]
    };
}

LocoNetMessageRaw loconet_message_long_ack_serialize(const LocoNetMessageLongAck *message) {
    LocoNetMessageRaw raw = loconet_message_raw_start();

    loconet_message_raw_add(&raw, LOCONET_OPC_LONG_ACK);
    loconet_message_raw_add(&raw, message->opcode);
    loconet_message_raw_add(&raw, message->response);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);

    return raw;
}


LocoNetMessageLocoSpeed loconet_message_loco_speed_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageLocoSpeed) {
        .slot = raw->data[1],
        .speed = raw->data[2]
    };
}

LocoNetMessageRaw loconet_message_loco_speed_serialize(const LocoNetMessageLocoSpeed *message) {
    LocoNetMessageRaw raw = loconet_message_raw_start();

    loconet_message_raw_add(&raw, LOCONET_OPC_LOCO_SPD);
    loconet_message_raw_add(&raw, message->slot);
    loconet_message_raw_add(&raw, message->speed);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);

    return raw;
}


LocoNetMessageSwitchRequest loconet_message_switch_request_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageSwitchRequest) {
        .address = (raw->data[1] & LOCONET_MASK_ADDRESS_LSB) + ((raw->data[2] & LOCONET_MASK_ADDRESS_MSB) << 7) + 1,
        .output = (raw->data[2] & LOCONET_MASK_SW_OUTPUT) ? LOCONET_SWITCH_OUTPUT_ON : LOCONET_SWITCH_OUTPUT_OFF,
        .direction = (raw->data[2] & LOCONET_MASK_SW_DIRECTION) ? LOCONET_SWITCH_DIRECTION_CLOSED : LOCONET_SWITCH_DIRECTION_THROWN,
    };
}

LocoNetMessageRaw loconet_message_switch_request_serialize(const LocoNetMessageSwitchRequest *message) {
    LocoNetMessageRaw raw = loconet_message_raw_start();

    loconet_message_raw_add(&raw, LOCONET_OPC_SW_REQ);
    loconet_message_raw_add(&raw, (message->address - 1) & LOCONET_MASK_ADDRESS_LSB);

    const uint8_t output = message->output ? LOCONET_MASK_SW_OUTPUT : 0;
    const uint8_t direction = (message->direction == LOCONET_SWITCH_DIRECTION_CLOSED) ? LOCONET_MASK_SW_DIRECTION : 0;
    loconet_message_raw_add(&raw, (((message->address- 1) >> 7) & LOCONET_MASK_ADDRESS_MSB) | output | direction);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);

    return raw;
}


LocoNetMessageSwitchStateRequest loconet_message_switch_state_request_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageSwitchStateRequest) {
        .address = (raw->data[1] & LOCONET_MASK_ADDRESS_LSB) + ((raw->data[2] & LOCONET_MASK_ADDRESS_MSB) << 7) + 1,
    };
}

LocoNetMessageRaw loconet_message_switch_state_request_serialize(const LocoNetMessageSwitchStateRequest *message) {
    LocoNetMessageRaw raw = loconet_message_raw_start();

    loconet_message_raw_add(&raw, LOCONET_OPC_SW_STATE);
    loconet_message_raw_add(&raw, (message->address - 1) & LOCONET_MASK_ADDRESS_LSB);
    loconet_message_raw_add(&raw, ((message->address- 1) >> 7) & LOCONET_MASK_ADDRESS_MSB);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);

    return raw;
}


/* Sensor address: IN1 = A6..A0, IN2 = 0,X,I,L,A10..A7; sensor number = (A10..A0 << 1 | I) + 1 */
LocoNetMessageInputReport loconet_message_input_report_deserialize(const LocoNetMessageRaw *raw) {
    const uint8_t in1 = raw->data[1];
    const uint8_t in2 = raw->data[2];
    const uint16_t a = ((in2 & LOCONET_MASK_ADDRESS_MSB) << 7) | (in1 & LOCONET_MASK_ADDRESS_LSB);
    const uint8_t i_bit = (in2 & LOCONET_MASK_INPUT_SOURCE) ? 1 : 0;

    return (LocoNetMessageInputReport) {
        .address = ((a << 1) | i_bit) + 1,
        .source = i_bit ? LOCONET_INPUT_SOURCE_SWITCH : LOCONET_INPUT_SOURCE_AUX,
        .state = (in2 & LOCONET_MASK_INPUT_STATE) ? LOCONET_INPUT_STATE_ON : LOCONET_INPUT_STATE_OFF,
    };
}

LocoNetMessageRaw loconet_message_input_report_serialize(const LocoNetMessageInputReport *message) {
    LocoNetMessageRaw raw = loconet_message_raw_start();
    const uint16_t n = message->address - 1;
    const uint16_t a = n >> 1;

    loconet_message_raw_add(&raw, LOCONET_OPC_INPUT_REP);
    loconet_message_raw_add(&raw, a & LOCONET_MASK_ADDRESS_LSB);
    loconet_message_raw_add(&raw, LOCONET_MASK_INPUT_CONTROL
                                  | ((a >> 7) & LOCONET_MASK_ADDRESS_MSB)
                                  | ((n & 1) ? LOCONET_MASK_INPUT_SOURCE : 0)
                                  | (message->state ? LOCONET_MASK_INPUT_STATE : 0));
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);

    return raw;
}


LocoNetMessageSwitchReport loconet_message_switch_report_deserialize(const LocoNetMessageRaw *raw) {
    const uint8_t sn2 = raw->data[2];
    const bool input = sn2 & LOCONET_MASK_SW_REPORT_INPUT;

    return (LocoNetMessageSwitchReport) {
        .address = (raw->data[1] & LOCONET_MASK_ADDRESS_LSB) + ((sn2 & LOCONET_MASK_ADDRESS_MSB) << 7) + 1,
        .type = input ? LOCONET_SWITCH_REPORT_INPUT : LOCONET_SWITCH_REPORT_OUTPUT,
        .closed_output_on = !input && (sn2 & LOCONET_MASK_SW_DIRECTION),
        .thrown_output_on = !input && (sn2 & LOCONET_MASK_SW_OUTPUT),
        .source = (input && (sn2 & LOCONET_MASK_INPUT_SOURCE)) ? LOCONET_INPUT_SOURCE_SWITCH : LOCONET_INPUT_SOURCE_AUX,
        .state = (input && (sn2 & LOCONET_MASK_INPUT_STATE)) ? LOCONET_INPUT_STATE_ON : LOCONET_INPUT_STATE_OFF,
    };
}


/* <OPC> 0E SLOT STAT1 ADR SPD DIRF TRK SS2 ADR2 SND ID1 ID2 CHK */
LocoNetMessageSlotData loconet_message_slot_data_deserialize(const LocoNetMessageRaw *raw) {
    const uint8_t *d = raw->data;
    return (LocoNetMessageSlotData) {
        .slot = d[2],
        .status = d[3],
        .address = (d[9] << 7) | d[4],
        .speed = d[5],
        .dirf = d[6],
        .track = d[7],
        .status2 = d[8],
        .sound = d[10],
        .throttle_id = (d[12] << 7) | d[11],
    };
}

LocoNetMessageRaw loconet_message_slot_data_serialize(const LocoNetMessageSlotData *message, LocoNetOPCode opcode) {
    LocoNetMessageRaw raw = loconet_message_raw_start();

    loconet_message_raw_add(&raw, opcode);
    loconet_message_raw_add(&raw, LOCONET_SLOT_DATA_SIZE);
    loconet_message_raw_add(&raw, message->slot & 0x7F);
    loconet_message_raw_add(&raw, message->status & 0x7F);
    loconet_message_raw_add(&raw, message->address & 0x7F);
    loconet_message_raw_add(&raw, message->speed & 0x7F);
    loconet_message_raw_add(&raw, message->dirf & 0x7F);
    loconet_message_raw_add(&raw, message->track & 0x7F);
    loconet_message_raw_add(&raw, message->status2 & 0x7F);
    loconet_message_raw_add(&raw, (message->address >> 7) & 0x7F);
    loconet_message_raw_add(&raw, message->sound & 0x7F);
    loconet_message_raw_add(&raw, message->throttle_id & 0x7F);
    loconet_message_raw_add(&raw, (message->throttle_id >> 7) & 0x7F);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);

    return raw;
}


/* Two-data-byte messages: <OPC> <A> <B> <CHK> */
static LocoNetMessageRaw two_byte_message(uint8_t opcode, uint8_t a, uint8_t b) {
    LocoNetMessageRaw raw = loconet_message_raw_start();
    loconet_message_raw_add(&raw, opcode);
    loconet_message_raw_add(&raw, a & 0x7F);
    loconet_message_raw_add(&raw, b & 0x7F);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);
    return raw;
}

LocoNetMessageLocoDirf loconet_message_loco_dirf_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageLocoDirf) { .slot = raw->data[1], .dirf = raw->data[2] };
}

LocoNetMessageRaw loconet_message_loco_dirf_serialize(const LocoNetMessageLocoDirf *message) {
    return two_byte_message(LOCONET_OPC_LOCO_DIRF, message->slot, message->dirf);
}

LocoNetMessageLocoSound loconet_message_loco_sound_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageLocoSound) { .slot = raw->data[1], .sound = raw->data[2] };
}

LocoNetMessageRaw loconet_message_loco_sound_serialize(const LocoNetMessageLocoSound *message) {
    return two_byte_message(LOCONET_OPC_LOCO_SND, message->slot, message->sound);
}

LocoNetMessageSlotStatus loconet_message_slot_status_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageSlotStatus) { .slot = raw->data[1], .status = raw->data[2] };
}

LocoNetMessageRaw loconet_message_slot_status_serialize(const LocoNetMessageSlotStatus *message) {
    return two_byte_message(LOCONET_OPC_SLOT_STAT1, message->slot, message->status);
}

LocoNetMessageRequestSlotData loconet_message_request_slot_data_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageRequestSlotData) { .slot = raw->data[1] };
}

LocoNetMessageRaw loconet_message_request_slot_data_serialize(const LocoNetMessageRequestSlotData *message) {
    return two_byte_message(LOCONET_OPC_RQ_SL_DATA, message->slot, 0);
}

LocoNetMessageMoveSlots loconet_message_move_slots_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageMoveSlots) { .source = raw->data[1], .destination = raw->data[2] };
}

LocoNetMessageRaw loconet_message_move_slots_serialize(const LocoNetMessageMoveSlots *message) {
    return two_byte_message(LOCONET_OPC_MOVE_SLOTS, message->source, message->destination);
}

LocoNetMessageRaw loconet_message_opcode_only_serialize(LocoNetOPCode opcode) {
    LocoNetMessageRaw raw = loconet_message_raw_start();
    loconet_message_raw_add(&raw, opcode);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);
    return raw;
}

/* OPC_IMM_PACKET: ED 0B 7F <REPS> <DHI> <IM1..IM5> <CHK>
 *   REPS: bits 6..4 = number of DCC bytes (no error byte), bits 2..0 = repeat count
 *   DHI:  bit n = bit 7 of IM(n+1); IMx carry the low 7 bits */
LocoNetMessageRaw loconet_message_dcc_functions_serialize(uint16_t address, LocoNetDccFunctionGroup group,
                                                          uint8_t bits, uint8_t repeats) {
    uint8_t dcc[5] = { 0 };
    uint8_t n = 0;

    if (address >= 1 && address <= 127) {
        dcc[n++] = (uint8_t)address;                    // short address
    } else {
        dcc[n++] = 0xC0 | ((address >> 8) & 0x3F);      // long address
        dcc[n++] = address & 0xFF;
    }

    switch (group) {
        case LOCONET_DCC_FUNCTIONS_F9_F12:  dcc[n++] = 0xA0 | (bits & 0x0F); break;   // 101SDDDD, S=0
        case LOCONET_DCC_FUNCTIONS_F13_F20: dcc[n++] = 0xDE; dcc[n++] = bits; break;
        case LOCONET_DCC_FUNCTIONS_F21_F28: dcc[n++] = 0xDF; dcc[n++] = bits; break;
    }

    uint8_t dhi = 0;
    for (int i = 0; i < 5; i++) {
        if (dcc[i] & 0x80) dhi |= (1 << i);
    }

    LocoNetMessageRaw raw = loconet_message_raw_start();
    loconet_message_raw_add(&raw, LOCONET_OPC_IMM_PACKET);
    loconet_message_raw_add(&raw, 0x0B);
    loconet_message_raw_add(&raw, 0x7F);
    loconet_message_raw_add(&raw, ((n & 0x07) << 4) | (repeats & 0x07));
    loconet_message_raw_add(&raw, dhi);
    for (int i = 0; i < 5; i++) loconet_message_raw_add(&raw, dcc[i] & 0x7F);
    loconet_message_raw_add(&raw, raw.checksum);
    loconet_message_raw_end(&raw);
    return raw;
}

/* <0xBF> <ADR_HI> <ADR_LO> <CHK>: address = ADR_HI << 7 | ADR_LO */
LocoNetMessageLocoAddress loconet_message_loco_address_deserialize(const LocoNetMessageRaw *raw) {
    return (LocoNetMessageLocoAddress) { .address = (raw->data[1] << 7) | raw->data[2] };
}

LocoNetMessageRaw loconet_message_loco_address_serialize(const LocoNetMessageLocoAddress *message) {
    return two_byte_message(LOCONET_OPC_LOCO_ADR, message->address >> 7, message->address);
}
