/**
 * @file local_config.example.h
 * @brief Copy to local_config.h (gitignored) to set your own defaults.
 *
 * Nothing here is secret, but it is specific to one home, so it stays out of
 * the repository. The Wi-Fi password is never set here: it is typed on the
 * setup page (see README).
 */
#pragma once

/// Address of your LumaBoard (scheme, host and port, no trailing slash).
#define DEFAULT_SERVER "http://192.168.1.20:8101"
