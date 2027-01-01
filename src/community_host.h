#ifndef KDC_COMMUNITY_HOST_H
#define KDC_COMMUNITY_HOST_H

/* The screen of the community courses and its downloads. Off until the player turns it on;
 * until then nothing is asked of any server. docs/community-courses.md. */
void KdcCommunityOpen(void);
const char *KdcCommunityWhyNot(void);
/* Takes what a download brought. Each frame, and each tick of a screen. */
void KdcCommunityPoll(void);

#endif
