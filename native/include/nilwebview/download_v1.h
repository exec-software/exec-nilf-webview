/* Optional explicit download approval for mounted browser views.
 * Copyright (C) 2026 Execute Software. SPDX-License-Identifier: MIT
 */
#ifndef NILWEBVIEW_DOWNLOAD_V1_H
#define NILWEBVIEW_DOWNLOAD_V1_H
#ifndef NILWEBVIEW_PROVIDER_V1_H
#error "Include the checked WebView provider ABI before download approval"
#endif

#define NILWV_DOWNLOAD_V1_SYMBOL "nilwebview_provider_v1_download"

enum nilwv_download_command_v1 {
    NILWV_DOWNLOAD_ENABLE = 1,
    NILWV_DOWNLOAD_POLL = 2,
    NILWV_DOWNLOAD_ACCEPT = 3,
    NILWV_DOWNLOAD_CANCEL = 4
};

/* ENABLE opts in a browser-enabled mounted view until close. ENABLE and POLL
 * require transfer=0. ACCEPT and CANCEL require a positive ID from this view's
 * requested event. Only ACCEPT takes a nonempty path, an absolute destination
 * chosen by the host. The suggested name is presentation data only. A rejected
 * path leaves the request pending. Publication never replaces a destination.
 *
 * Success returns number=0 and empty text, except POLL returns one JSON object
 * {id,state,url,name,received,total,detail} or empty text when drained. States
 * are requested, progress, completed, cancelled and failed. Unknown total=-1.
 * One transfer per view, including a pending decision or unread terminal event.
 * Continue pumping the base poll. All spans follow the base ABI lifetime. */
typedef void (NILWV_CALL *nilwv_download_v1_fn)(
    nilwv_context_v1 *, int64_t window, int64_t command, int64_t transfer,
    nilwv_text_v1 path, nilwv_result_v1 *);

#endif
