// Native chat previews reuse the viewer's URL, profile, parcel and texture paths.
#pragma once
#include "lluuid.h"
#include <string>

class LLChat;

namespace ssnewui
{
enum class ChatCardKind { None, Avatar, Place, Image, InventoryImage };
struct ChatCardRef
{
    ChatCardKind kind = ChatCardKind::None;
    LLUUID id;
    std::string url;
};
struct ChatCardView
{
    std::string title, text, pictureSource;
    F32 imageAspect = 0;
    bool keepPrevious = true;
    bool animated = false; // an animated GIF / WebP link: pictureSource is its first frame (chatCardFrame plays it)
};
ChatCardRef chatCardRef(const std::string& text);
ChatCardView chatCardView(const ChatCardRef& ref, const LLChat& chat, bool alreadyShown);
void openChatCard(const ChatCardRef& ref, const LLChat& chat);
void clearChatCards();

// #265 Animated image cards (ChatImageAnimate as the classic chat preview: never, while hovered, always). One player per
// link, shared by every window showing it (the atlas leases a texture once: two players would retire each other's frame),
// at most sschatimg::kMaxPlayingCards at once. A window asks, each frame, only for its cards in view that play now, the
// newest first (`rank` 0, 1, ...); a card asked for no longer rests on its first frame (its frame's lease goes) and its
// player is let go after sschatimg::kCardRestGrace. The frames are the thumbnail cache's own (LLChatImageCache, under its
// budget); a player holds two atlas leases at most.
//
// Once per frame before any window asks (idempotent): the replaced frames' leases go (drawn over at the last capture), the
// players not asked for since the last frame rest, those resting past the grace are let go.
void chatCardsFrame(F64 now);
// The frame to show now for the card of `url` (an animated image link) as a resident picture source; empty: show the card's
// own still (its first frame, ChatCardView::pictureSource), as when the budget is spent or the frame is still uploading.
std::string chatCardFrame(const std::string& url, int rank, F64 now);
}
