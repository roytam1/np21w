/**
 * @file	npdisp_gdipatch_api.h
 * @brief	Interface of the Neko Project II Display Adapter GDI Patch
 */

#pragma once

#if defined(SUPPORT_WAB_NPDISP) && defined(SUPPORT_NPDISP_GDIPATCH)

struct _tagNPDISP_REQUEST;

UINT16 npdisp_gdipatch_command(const _tagNPDISP_REQUEST& req);

#endif
