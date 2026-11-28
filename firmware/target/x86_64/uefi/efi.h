/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
 *
 * Minimal UEFI definitions: only the tables and protocols Rockbox uses.
 * Layouts follow the UEFI 2.x specification.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#ifndef __EFI_H__
#define __EFI_H__

#include <stdint.h>
#include <stddef.h>

#define EFIAPI __attribute__((ms_abi))

typedef uint64_t efi_status_t;
typedef void *efi_handle_t;
typedef void *efi_event_t;
typedef uint64_t efi_tpl_t;
typedef uint16_t efi_char16_t;

#define EFI_SUCCESS             0
#define EFI_ERROR_BIT           (1ull << 63)
#define EFI_ERROR(s)            (((s) & EFI_ERROR_BIT) != 0)
#define EFI_NOT_READY           (EFI_ERROR_BIT | 6)
#define EFI_NOT_FOUND           (EFI_ERROR_BIT | 14)
#define EFI_TIMEOUT             (EFI_ERROR_BIT | 18)

#define TPL_APPLICATION         4
#define TPL_CALLBACK            8
#define TPL_NOTIFY              16
#define TPL_HIGH_LEVEL          31

#define EVT_TIMER               0x80000000u
#define EVT_NOTIFY_SIGNAL       0x00000200u

enum efi_timer_delay { TimerCancel, TimerPeriodic, TimerRelative };
enum efi_locate_search_type { AllHandles, ByRegisterNotify, ByProtocol };
enum efi_reset_type { EfiResetCold, EfiResetWarm, EfiResetShutdown };

#define EFI_OPEN_PROTOCOL_GET_PROTOCOL 0x00000002

typedef struct {
    uint32_t data1;
    uint16_t data2;
    uint16_t data3;
    uint8_t  data4[8];
} efi_guid_t;

typedef struct {
    uint64_t signature;
    uint32_t revision;
    uint32_t header_size;
    uint32_t crc32;
    uint32_t reserved;
} efi_table_header_t;

typedef struct {
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
    uint8_t  pad1;
    uint32_t nanosecond;
    int16_t  timezone;
    uint8_t  daylight;
    uint8_t  pad2;
} efi_time_t;

typedef void (EFIAPI *efi_event_notify_t)(efi_event_t event, void *context);

typedef struct {
    efi_table_header_t hdr;
    efi_tpl_t    (EFIAPI *raise_tpl)(efi_tpl_t new_tpl);
    void         (EFIAPI *restore_tpl)(efi_tpl_t old_tpl);
    efi_status_t (EFIAPI *allocate_pages)(int type, int mem_type,
                                          uint64_t pages, uint64_t *addr);
    efi_status_t (EFIAPI *free_pages)(uint64_t addr, uint64_t pages);
    void *get_memory_map;
    efi_status_t (EFIAPI *allocate_pool)(int mem_type, uint64_t size,
                                         void **buffer);
    efi_status_t (EFIAPI *free_pool)(void *buffer);
    efi_status_t (EFIAPI *create_event)(uint32_t type, efi_tpl_t tpl,
                                        efi_event_notify_t fn, void *ctx,
                                        efi_event_t *event);
    efi_status_t (EFIAPI *set_timer)(efi_event_t event, int type,
                                     uint64_t trigger_time);
    efi_status_t (EFIAPI *wait_for_event)(uint64_t n, efi_event_t *events,
                                          uint64_t *index);
    void *signal_event;
    efi_status_t (EFIAPI *close_event)(efi_event_t event);
    efi_status_t (EFIAPI *check_event)(efi_event_t event);
    void *install_protocol_interface;
    void *reinstall_protocol_interface;
    void *uninstall_protocol_interface;
    efi_status_t (EFIAPI *handle_protocol)(efi_handle_t handle,
                                           const efi_guid_t *protocol,
                                           void **interface);
    void *reserved;
    void *register_protocol_notify;
    void *locate_handle;
    void *locate_device_path;
    void *install_configuration_table;
    void *load_image;
    void *start_image;
    void *exit;
    void *unload_image;
    void *exit_boot_services;
    void *get_next_monotonic_count;
    efi_status_t (EFIAPI *stall)(uint64_t microseconds);
    efi_status_t (EFIAPI *set_watchdog_timer)(uint64_t timeout,
                                              uint64_t code, uint64_t size,
                                              efi_char16_t *data);
    void *connect_controller;
    void *disconnect_controller;
    efi_status_t (EFIAPI *open_protocol)(efi_handle_t handle,
                                         const efi_guid_t *protocol,
                                         void **interface,
                                         efi_handle_t agent,
                                         efi_handle_t controller,
                                         uint32_t attributes);
    void *close_protocol;
    void *open_protocol_information;
    void *protocols_per_handle;
    efi_status_t (EFIAPI *locate_handle_buffer)(int search_type,
                                                const efi_guid_t *protocol,
                                                void *search_key,
                                                uint64_t *count,
                                                efi_handle_t **buffer);
    efi_status_t (EFIAPI *locate_protocol)(const efi_guid_t *protocol,
                                           void *registration,
                                           void **interface);
} efi_boot_services_t;

typedef struct {
    efi_table_header_t hdr;
    efi_status_t (EFIAPI *get_time)(efi_time_t *time, void *capabilities);
    efi_status_t (EFIAPI *set_time)(efi_time_t *time);
    void *get_wakeup_time;
    void *set_wakeup_time;
    void *set_virtual_address_map;
    void *convert_pointer;
    void *get_variable;
    void *get_next_variable_name;
    void *set_variable;
    void *get_next_high_monotonic_count;
    void (EFIAPI *reset_system)(int type, efi_status_t status,
                                uint64_t data_size, void *data);
} efi_runtime_services_t;

/* Simple Text Input */
typedef struct {
    uint16_t scan_code;
    efi_char16_t unicode_char;
} efi_input_key_t;

#define EFI_SCAN_UP     0x01
#define EFI_SCAN_DOWN   0x02
#define EFI_SCAN_RIGHT  0x03
#define EFI_SCAN_LEFT   0x04
#define EFI_SCAN_HOME   0x05
#define EFI_SCAN_END    0x06
#define EFI_SCAN_INSERT 0x07
#define EFI_SCAN_DELETE 0x08
#define EFI_SCAN_PGUP   0x09
#define EFI_SCAN_PGDN   0x0a
#define EFI_SCAN_F1     0x0b
#define EFI_SCAN_F2     0x0c
#define EFI_SCAN_F3     0x0d
#define EFI_SCAN_F4     0x0e
#define EFI_SCAN_F5     0x0f
#define EFI_SCAN_F6     0x10
#define EFI_SCAN_F7     0x11
#define EFI_SCAN_F8     0x12
#define EFI_SCAN_F9     0x13
#define EFI_SCAN_F10    0x14
#define EFI_SCAN_ESC    0x17

typedef struct efi_simple_text_input {
    efi_status_t (EFIAPI *reset)(struct efi_simple_text_input *self,
                                 uint8_t extended);
    efi_status_t (EFIAPI *read_key_stroke)(struct efi_simple_text_input *self,
                                           efi_input_key_t *key);
    efi_event_t wait_for_key;
} efi_simple_text_input_t;

#define EFI_SIMPLE_TEXT_INPUT_PROTOCOL_GUID \
    { 0x387477c1, 0x69c7, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b} }

/* Device Path: just enough to recognise the PS/2 keyboard by its ACPI node */
#define EFI_DEVICE_PATH_PROTOCOL_GUID \
    { 0x09576e91, 0x6d3f, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b} }

#define EFI_DP_TYPE_ACPI        0x02    /* ACPI device path */
#define EFI_DP_SUBTYPE_ACPI     0x01    /* _HID/_UID node */
#define EFI_DP_TYPE_END         0x7f    /* end of the whole path */

/* EISA-packed "PNP0303": the ACPI _HID of the standard PS/2 keyboard */
#define EFI_PNP_ID(n)           ((uint32_t)(((n) << 16) | 0x41d0))
#define EFI_PNP_KEYBOARD        EFI_PNP_ID(0x0303)

typedef struct {
    uint8_t type;
    uint8_t subtype;
    uint8_t length[2];      /* node length, little-endian 16-bit */
} efi_device_path_t;

typedef struct {
    efi_device_path_t header;
    uint32_t hid;
    uint32_t uid;
} efi_acpi_device_path_t;

typedef efi_status_t (EFIAPI *efi_disconnect_controller_t)(
    efi_handle_t controller, efi_handle_t driver_image, efi_handle_t child);

typedef efi_status_t (EFIAPI *efi_connect_controller_t)(
    efi_handle_t controller, efi_handle_t *driver_image,
    void *remaining_device_path, uint8_t recursive);

/* USB I/O: the firmware exposes every USB device through this protocol. After
 * disconnecting the firmware's own keyboard driver we use it to talk to a HID
 * boot keyboard directly -- interrupt transfers of the 8-byte boot report,
 * which is a snapshot of the currently-pressed keys, so we get real releases. */
#define EFI_USB_IO_PROTOCOL_GUID \
    { 0x2b2f68d6, 0x0cd2, 0x44cf, {0x8e, 0x8b, 0xbb, 0xa2, 0x0b, 0x1b, 0x5b, 0x75} }

enum efi_usb_data_direction { EfiUsbDataIn, EfiUsbDataOut, EfiUsbNoData };

typedef struct {
    uint8_t request_type;
    uint8_t request;
    uint16_t value;
    uint16_t index;
    uint16_t length;
} __attribute__((packed)) efi_usb_device_request_t;

typedef struct {
    uint8_t length;
    uint8_t descriptor_type;
    uint8_t interface_number;
    uint8_t alternate_setting;
    uint8_t num_endpoints;
    uint8_t interface_class;
    uint8_t interface_subclass;
    uint8_t interface_protocol;
    uint8_t interface;
} __attribute__((packed)) efi_usb_interface_descriptor_t;

typedef struct {
    uint8_t length;
    uint8_t descriptor_type;
    uint8_t endpoint_address;
    uint8_t attributes;
    uint16_t max_packet_size;
    uint8_t interval;
} __attribute__((packed)) efi_usb_endpoint_descriptor_t;

/* HID boot keyboard: interface class 3, boot subclass 1, keyboard protocol 1 */
#define USB_CLASS_HID           0x03
#define USB_SUBCLASS_BOOT       0x01
#define USB_PROTOCOL_KEYBOARD   0x01
#define USB_ENDPOINT_TYPE_MASK  0x03    /* bmAttributes transfer-type field */
#define USB_ENDPOINT_INTERRUPT  0x03
#define USB_ENDPOINT_DIR_IN     0x80    /* bEndpointAddress direction bit */

/* HID class requests. bmRequestType 0x21 = host->device, class, interface;
 * 0xa1 = device->host, class, interface (for GET_REPORT). */
#define USB_HID_SET_REQ_TYPE    0x21
#define USB_HID_GET_REQ_TYPE    0xa1
#define USB_HID_SET_IDLE        0x0a
#define USB_HID_SET_PROTOCOL    0x0b
#define USB_HID_GET_REPORT      0x01
#define USB_HID_GET_PROTOCOL    0x03
#define USB_HID_INPUT_REPORT    0x01    /* wValue high byte: input report type */
#define USB_HID_BOOT_PROTOCOL   0x00
#define USB_HID_REPORT_PROTOCOL 0x01

/* Async interrupt transfer callback: the firmware's USB stack calls this with
 * each report it reads from the endpoint, so we never block on a read. UEFI
 * BOOLEAN is a UINT8 and UINTN is 64-bit on x86-64. */
typedef efi_status_t (EFIAPI *efi_usb_async_callback_t)(void *data,
                                                        uint64_t data_length,
                                                        void *context,
                                                        uint32_t status);

typedef struct efi_usb_io {
    efi_status_t (EFIAPI *control_transfer)(struct efi_usb_io *self,
                                            efi_usb_device_request_t *request,
                                            int direction, uint32_t timeout,
                                            void *data, uint64_t data_length,
                                            uint32_t *status);
    void *bulk_transfer;
    /* The firmware polls the endpoint for us and calls cb with each report;
     * this is how edk2's UsbKbDxe drives a keyboard without ever blocking. */
    efi_status_t (EFIAPI *async_interrupt_transfer)(struct efi_usb_io *self,
                                        uint8_t endpoint,
                                        uint8_t is_new_transfer,
                                        uint64_t polling_interval,
                                        uint64_t data_length,
                                        efi_usb_async_callback_t cb,
                                        void *context);
    efi_status_t (EFIAPI *sync_interrupt_transfer)(struct efi_usb_io *self,
                                                   uint8_t endpoint, void *data,
                                                   uint64_t *data_length,
                                                   uint64_t timeout,
                                                   uint32_t *status);
    void *isochronous_transfer;
    void *async_isochronous_transfer;
    void *get_device_descriptor;
    void *get_config_descriptor;
    efi_status_t (EFIAPI *get_interface_descriptor)(struct efi_usb_io *self,
                                    efi_usb_interface_descriptor_t *descriptor);
    efi_status_t (EFIAPI *get_endpoint_descriptor)(struct efi_usb_io *self,
                                    uint8_t index,
                                    efi_usb_endpoint_descriptor_t *descriptor);
    void *get_string_descriptor;
    void *get_supported_languages;
    void *port_reset;
} efi_usb_io_t;

/* Simple Text Output */
typedef struct efi_simple_text_output {
    void *reset;
    efi_status_t (EFIAPI *output_string)(struct efi_simple_text_output *self,
                                         const efi_char16_t *string);
    void *test_string;
    void *query_mode;
    void *set_mode;
    void *set_attribute;
    efi_status_t (EFIAPI *clear_screen)(struct efi_simple_text_output *self);
    void *set_cursor_position;
    efi_status_t (EFIAPI *enable_cursor)(struct efi_simple_text_output *self,
                                         uint8_t visible);
    void *mode;
} efi_simple_text_output_t;

typedef struct {
    efi_table_header_t hdr;
    efi_char16_t *firmware_vendor;
    uint32_t firmware_revision;
    efi_handle_t console_in_handle;
    efi_simple_text_input_t *con_in;
    efi_handle_t console_out_handle;
    efi_simple_text_output_t *con_out;
    efi_handle_t standard_error_handle;
    efi_simple_text_output_t *std_err;
    efi_runtime_services_t *runtime_services;
    efi_boot_services_t *boot_services;
    uint64_t number_of_table_entries;
    void *configuration_table;
} efi_system_table_t;

/* Loaded Image */
#define EFI_LOADED_IMAGE_PROTOCOL_GUID \
    { 0x5b1b31a1, 0x9562, 0x11d2, {0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b} }

typedef struct {
    uint32_t revision;
    efi_handle_t parent_handle;
    efi_system_table_t *system_table;
    efi_handle_t device_handle;
    void *file_path;
    void *reserved;
    uint32_t load_options_size;
    void *load_options;
    void *image_base;
    uint64_t image_size;
    int image_code_type;
    int image_data_type;
    void *unload;
} efi_loaded_image_t;

/* Graphics Output */
#define EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID \
    { 0x9042a9de, 0x23dc, 0x4a38, {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a} }

enum efi_gop_pixel_format {
    PixelRedGreenBlueReserved8BitPerColor,
    PixelBlueGreenRedReserved8BitPerColor,
    PixelBitMask,
    PixelBltOnly,
};

typedef struct {
    uint32_t version;
    uint32_t horizontal_resolution;
    uint32_t vertical_resolution;
    int pixel_format;
    uint32_t red_mask, green_mask, blue_mask, reserved_mask;
    uint32_t pixels_per_scan_line;
} efi_gop_mode_info_t;

typedef struct {
    uint32_t max_mode;
    uint32_t mode;
    efi_gop_mode_info_t *info;
    uint64_t size_of_info;
    uint64_t frame_buffer_base;
    uint64_t frame_buffer_size;
} efi_gop_mode_t;

enum efi_gop_blt_operation {
    EfiBltVideoFill,
    EfiBltVideoToBltBuffer,
    EfiBltBufferToVideo,
    EfiBltVideoToVideo,
};

typedef struct efi_gop {
    efi_status_t (EFIAPI *query_mode)(struct efi_gop *self, uint32_t mode,
                                      uint64_t *size,
                                      efi_gop_mode_info_t **info);
    efi_status_t (EFIAPI *set_mode)(struct efi_gop *self, uint32_t mode);
    efi_status_t (EFIAPI *blt)(struct efi_gop *self, uint32_t *buffer,
                               int operation, uint64_t src_x, uint64_t src_y,
                               uint64_t dst_x, uint64_t dst_y,
                               uint64_t width, uint64_t height,
                               uint64_t delta);
    efi_gop_mode_t *mode;
} efi_gop_t;

/* Block I/O */
#define EFI_BLOCK_IO_PROTOCOL_GUID \
    { 0x964e5b21, 0x6459, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b} }

typedef struct {
    uint32_t media_id;
    uint8_t removable_media;
    uint8_t media_present;
    uint8_t logical_partition;
    uint8_t read_only;
    uint8_t write_caching;
    uint32_t block_size;
    uint32_t io_align;
    uint64_t last_block;
} efi_block_io_media_t;

typedef struct efi_block_io {
    uint64_t revision;
    efi_block_io_media_t *media;
    efi_status_t (EFIAPI *reset)(struct efi_block_io *self, uint8_t verify);
    efi_status_t (EFIAPI *read_blocks)(struct efi_block_io *self,
                                       uint32_t media_id, uint64_t lba,
                                       uint64_t size, void *buffer);
    efi_status_t (EFIAPI *write_blocks)(struct efi_block_io *self,
                                        uint32_t media_id, uint64_t lba,
                                        uint64_t size, const void *buffer);
    efi_status_t (EFIAPI *flush_blocks)(struct efi_block_io *self);
} efi_block_io_t;

/* Set up by crt0.S before anything else runs */
extern efi_handle_t efi_image_handle;
extern efi_system_table_t *efi_system_table;

#define efi_bs (efi_system_table->boot_services)
#define efi_rt (efi_system_table->runtime_services)

#endif /* __EFI_H__ */
