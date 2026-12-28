/* Optional persistent GTK4 website storage for WebView v1.
 * Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
 */
#ifndef NILWEBVIEW_PROFILE_V1_H
#define NILWEBVIEW_PROFILE_V1_H
#ifndef NILWEBVIEW_PROVIDER_V1_H
#error "Include the checked WebView provider ABI before profile mounting"
#endif

#define NILWV_MOUNT_PROFILE_GTK4_V1_SYMBOL "nilwebview_provider_v1_mount_profile_gtk4"

/* The GTK4 mount contract applies. directory identifies an existing private
 * host-owned directory, not a URL, website assertion or native pointer. */
typedef void (NILWV_CALL *nilwv_mount_profile_gtk4_v1_fn)(
    nilwv_context_v1 *, void *parent_box, nilwv_text_v1 directory, nilwv_result_v1 *);

#endif
