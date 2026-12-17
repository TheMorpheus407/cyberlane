// One speech channel for MERIDIAN and the figures (pure). When several voices came at once, one was sometimes cut
// off: at a match's start "Thank you for holding" was all that was heard. So nothing cuts a line
// that has started. Lines that come while one is spoken wait; when it has ended and a breath has passed, the
// announcer's calls go first (AnnouncerQueue orders them and drops what waited too long), then the figures' lines
// by priority and arrival. A figure's line that has waited past its stale time is dropped, not played late.

#include "client/audio/speechChannel.h"
