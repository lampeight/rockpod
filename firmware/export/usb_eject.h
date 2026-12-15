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
#ifndef USB_EJECT_H
#define USB_EJECT_H

#include <stdbool.h>
#include <stdint.h>

/* Device-side evidence for a logical USB eject.
 *
 * The state is deliberately conservative: evidence becomes valid only after
 * every exposed unit has a checked cache flush, a successful eject, and a
 * completion recorded in the current storage session. Reset, reconfiguration,
 * disconnect, a new storage session or renewed media access invalidates the
 * evidence and rejects completions from an older session. The device cannot
 * observe the host application's outcome, so this evidence never claims that
 * the host acknowledged release. */

enum usb_eject_connection {
    USB_EJECT_CONNECTION_NONE = 0,
    USB_EJECT_CONNECTION_CHARGE_ONLY,
    USB_EJECT_CONNECTION_DATA,
    USB_EJECT_CONNECTION_AMBIGUOUS,
};

enum usb_eject_invalidation {
    USB_EJECT_INVALID_NONE = 0,
    USB_EJECT_INVALID_RESET,
    USB_EJECT_INVALID_RECONFIGURED,
    USB_EJECT_INVALID_DISCONNECTED,
    USB_EJECT_INVALID_RENEWED_ACCESS,
    USB_EJECT_INVALID_LOAD,
    USB_EJECT_INVALID_FLUSH_FAILED,
    USB_EJECT_INVALID_EJECT_FAILED,
    USB_EJECT_INVALID_AMBIGUOUS,
    USB_EJECT_INVALID_STALE_EVENT,
};

struct usb_eject_evidence {
    uint32_t session_id;
    uint32_t units_present;
    uint32_t units_flushed;
    uint32_t units_released;
    uint32_t units_completed;
    uint8_t connection;
    uint8_t invalidation;
    bool session_open;
    bool uncertain;
    bool all_units_verified;
};

void usb_eject_evidence_reset(void);
uint32_t usb_eject_evidence_session(void);
void usb_eject_evidence_set_connection(enum usb_eject_connection connection);
void usb_eject_evidence_begin_session(uint32_t present_mask);
void usb_eject_evidence_invalidate(enum usb_eject_invalidation reason);
void usb_eject_evidence_note_access(uint8_t lun);
bool usb_eject_evidence_note_flush(uint32_t session_id, uint8_t lun,
                                   bool ok, uint32_t command_tag);
bool usb_eject_evidence_note_eject(uint32_t session_id, uint8_t lun,
                                   bool ok, uint32_t command_tag);
void usb_eject_evidence_get(struct usb_eject_evidence *out);
bool usb_eject_evidence_accept(uint32_t expected_session,
                               struct usb_eject_evidence *out);

#endif /* USB_EJECT_H */
