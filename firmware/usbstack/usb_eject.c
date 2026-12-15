/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\___/\___/ ___\ \___ \/___/ \__/|_|_|
 *                     \/            \/     \/    \/    \/             \/
 * $Id$
 *
 * Copyright (C) 2026 Deckard contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
 * CONDITIONS OF ANY KIND, either express or implied.  See the License for
 * the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/
#include "usb_eject.h"

#define USB_EJECT_MAX_UNITS 8

struct eject_state {
    uint32_t session_id;
    uint32_t units_present;
    uint32_t units_flushed;
    uint32_t units_released;
    uint32_t units_completed;
    uint8_t connection;
    uint8_t invalidation;
    bool session_open;
    bool uncertain;
};

static struct eject_state state = {
    .session_id = 1,
    .units_present = 0,
    .units_flushed = 0,
    .units_released = 0,
    .units_completed = 0,
    .connection = USB_EJECT_CONNECTION_NONE,
    .invalidation = USB_EJECT_INVALID_DISCONNECTED,
    .session_open = false,
    .uncertain = false,
};

static uint32_t unit_bit(uint8_t lun)
{
    if (lun >= USB_EJECT_MAX_UNITS)
        return 0;
    return 1u << lun;
}

static void bump_session(void)
{
    state.session_id++;
    if (state.session_id == 0)
        state.session_id = 1;
}

void usb_eject_evidence_reset(void)
{
    bump_session();
    state.units_present = 0;
    state.units_flushed = 0;
    state.units_released = 0;
    state.units_completed = 0;
    state.connection = USB_EJECT_CONNECTION_NONE;
    state.invalidation = USB_EJECT_INVALID_DISCONNECTED;
    state.session_open = false;
    state.uncertain = false;
}

uint32_t usb_eject_evidence_session(void)
{
    return state.session_id;
}

void usb_eject_evidence_set_connection(enum usb_eject_connection connection)
{
    bump_session();
    state.units_present = 0;
    state.units_flushed = 0;
    state.units_released = 0;
    state.units_completed = 0;
    state.session_open = false;
    state.connection = (uint8_t)connection;
    switch (connection) {
    case USB_EJECT_CONNECTION_CHARGE_ONLY:
        state.invalidation = USB_EJECT_INVALID_NONE;
        state.uncertain = false;
        break;
    case USB_EJECT_CONNECTION_NONE:
        state.invalidation = USB_EJECT_INVALID_DISCONNECTED;
        state.uncertain = false;
        break;
    case USB_EJECT_CONNECTION_DATA:
        state.invalidation = USB_EJECT_INVALID_AMBIGUOUS;
        state.uncertain = true;
        break;
    case USB_EJECT_CONNECTION_AMBIGUOUS:
    default:
        state.invalidation = USB_EJECT_INVALID_AMBIGUOUS;
        state.uncertain = true;
        break;
    }
}

void usb_eject_evidence_begin_session(uint32_t present_mask)
{
    bump_session();
    state.units_present = present_mask & ((1u << USB_EJECT_MAX_UNITS) - 1u);
    state.units_flushed = 0;
    state.units_released = 0;
    state.units_completed = 0;
    state.connection = USB_EJECT_CONNECTION_DATA;
    state.invalidation = USB_EJECT_INVALID_NONE;
    state.session_open = true;
    state.uncertain = false;
}

void usb_eject_evidence_invalidate(enum usb_eject_invalidation reason)
{
    bump_session();
    state.units_flushed = 0;
    state.units_released = 0;
    state.units_completed = 0;
    state.invalidation = (uint8_t)reason;
    switch (reason) {
    case USB_EJECT_INVALID_RESET:
    case USB_EJECT_INVALID_RECONFIGURED:
    case USB_EJECT_INVALID_AMBIGUOUS:
        state.session_open = false;
        state.units_present = 0;
        state.connection = USB_EJECT_CONNECTION_AMBIGUOUS;
        state.uncertain = true;
        break;
    case USB_EJECT_INVALID_DISCONNECTED:
        state.session_open = false;
        state.units_present = 0;
        state.connection = USB_EJECT_CONNECTION_NONE;
        state.uncertain = false;
        break;
    case USB_EJECT_INVALID_RENEWED_ACCESS:
    case USB_EJECT_INVALID_LOAD:
        /* The cable is still attached and storage remains open, but any
         * earlier release or flush evidence is no longer current. */
        state.uncertain = false;
        break;
    case USB_EJECT_INVALID_FLUSH_FAILED:
    case USB_EJECT_INVALID_EJECT_FAILED:
        state.uncertain = true;
        break;
    case USB_EJECT_INVALID_NONE:
    case USB_EJECT_INVALID_STALE_EVENT:
    default:
        state.uncertain = true;
        break;
    }
}

void usb_eject_evidence_note_access(uint8_t lun)
{
    uint32_t bit = unit_bit(lun);

    if (bit == 0)
        return;
    if ((state.units_released | state.units_completed) & bit) {
        usb_eject_evidence_invalidate(USB_EJECT_INVALID_RENEWED_ACCESS);
        return;
    }
    state.units_flushed &= ~bit;
    state.units_released &= ~bit;
    state.units_completed &= ~bit;
}

bool usb_eject_evidence_note_flush(uint32_t session_id, uint8_t lun,
                                   bool ok, uint32_t command_tag)
{
    uint32_t bit = unit_bit(lun);

    (void)command_tag;
    if (session_id == 0 || session_id != state.session_id)
        return false;
    if (!state.session_open || bit == 0 || !(state.units_present & bit))
        return false;
    if (!ok) {
        usb_eject_evidence_invalidate(USB_EJECT_INVALID_FLUSH_FAILED);
        return false;
    }
    state.units_flushed |= bit;
    state.invalidation = USB_EJECT_INVALID_NONE;
    state.uncertain = false;
    return true;
}

bool usb_eject_evidence_note_eject(uint32_t session_id, uint8_t lun,
                                   bool ok, uint32_t command_tag)
{
    uint32_t bit = unit_bit(lun);

    (void)command_tag;
    if (session_id == 0 || session_id != state.session_id)
        return false;
    if (!state.session_open || bit == 0 || !(state.units_present & bit))
        return false;
    if (!(state.units_flushed & bit))
        return false;
    if (!ok) {
        state.units_released = 0;
        state.units_completed = 0;
        bump_session();
        state.invalidation = USB_EJECT_INVALID_EJECT_FAILED;
        state.uncertain = true;
        return false;
    }
    state.units_released |= bit;
    state.units_completed |= bit;
    state.invalidation = USB_EJECT_INVALID_NONE;
    state.uncertain = false;
    return true;
}

static void fill_snapshot(struct usb_eject_evidence *out)
{
    uint32_t present = state.units_present;

    out->session_id = state.session_id;
    out->units_present = present;
    out->units_flushed = state.units_flushed & present;
    out->units_released = state.units_released & present;
    out->units_completed = state.units_completed & present;
    out->connection = state.connection;
    out->invalidation = state.invalidation;
    out->session_open = state.session_open;
    out->uncertain = state.uncertain;
    out->all_units_verified =
        state.session_open &&
        state.connection == USB_EJECT_CONNECTION_DATA &&
        state.invalidation == USB_EJECT_INVALID_NONE &&
        !state.uncertain &&
        present != 0 &&
        (out->units_flushed & present) == present &&
        (out->units_released & present) == present &&
        (out->units_completed & present) == present;
}

void usb_eject_evidence_get(struct usb_eject_evidence *out)
{
    if (out == 0)
        return;
    fill_snapshot(out);
}

bool usb_eject_evidence_accept(uint32_t expected_session,
                               struct usb_eject_evidence *out)
{
    if (out == 0)
        return false;
    fill_snapshot(out);
    if (expected_session == 0 || expected_session != state.session_id) {
        out->all_units_verified = false;
        out->invalidation = USB_EJECT_INVALID_STALE_EVENT;
        out->uncertain = true;
        return false;
    }
    return out->all_units_verified;
}
