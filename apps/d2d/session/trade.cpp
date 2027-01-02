// SPDX-License-Identifier: GPL-3.0-or-later
// ClientSession (session.hpp): the trade window with another player, for a game.exe host's trade (NetGame::Trade)
// and d2d's own LAN game's (View::trade). The rest is in this directory.
#include "render/canvas.hpp"
#include "session.hpp"

#include "items/cursor.hpp"
#include "panels/panels.hpp"
#include "session/lan_trade.hpp"

#include <d2s_items.hpp>
#include <protocol.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace d2d::client {

// NetGame::Trade's states: 0 none, 1 we asked, 2 they asked us, 3 and up the window (5 they accepted, 7 we did).
auto ClientSession::trade_state() const -> int { return net_game ? net_game->trade.state : lan_trade_state(view.trade); }

auto ClientSession::trade_partner() const -> std::string {
        std::string with;
        if (!net_game) with = view.trade.name;
        else if (with = net_game->trade.with_name; with.empty()) {
            if (const auto partner = net_game->units.find(net_game->trade.with); partner != net_game->units.end()) with = partner->second.name;
        }
        return with.empty() ? "Another player" : with;
    }

// A d2d LAN game's offers are our items on the trade page and View::trade's; a game.exe host's are NetGame::Trade's
// and its stock.
auto ClientSession::offered_items(bool ours) const -> std::vector<const d2d::d2s::Item*> {
        std::vector<const d2d::d2s::Item*> items;
        if (!net_game) {
            if (!ours) { for (const auto& item : view.trade.theirs) items.push_back(&item); }
            else {
                for (const auto& item : character.items)
                    if (item.location == d2d::d2s::item_location::kStored && item.panel == d2d::d2s::item_panel::kTrade) items.push_back(&item);
            }
        } else if (ours) {
            for (const auto& item : net_game->trade.ours) items.push_back(&item);
        } else {
            for (const auto& [id, item] : net_game->store_items) items.push_back(&item);
        }
        return items;
    }

auto ClientSession::offered_gold(bool ours) const -> std::uint32_t {
        if (net_game) return ours ? net_game->trade.our_gold : net_game->trade.their_gold;
        return std::uint32_t(std::max(ours ? view.trade.our_gold : view.trade.their_gold, 0));
    }

// Accept, a request's or the window's.
auto ClientSession::trade_accept() -> void {
        if (!net_game) { if (const auto pressed = lan_trade_accept(view.trade)) send(*pressed); return; }
        auto& trade = net_game->trade;
        if (trade.state == 2) net_game->trade_answer(true);
        else if (trade.state >= 3 && trade.state != 7) net_game->trade_accept();
    }

// Decline, Cancel or Esc (0x4f 2).
auto ClientSession::trade_decline() -> void {
        if (!net_game) send(cmd::TradeButton{ cmd::TradeButton::cancel });
        else if (net_game->trade.state == 2) net_game->trade_answer(false);
        else net_game->trade_cancel();
    }

// The gold box's OK (FUN_004b9110: 0x4f 8). The host takes the accepts back itself.
auto ClientSession::trade_offer_gold(std::uint32_t gold) -> void {
        if (net_game) net_game->trade_gold(gold);
        else send(cmd::TradeButton{ cmd::TradeButton::gold, gold });
    }

// A click on our grid: the hand's item goes into the offer (0x18, buffer 2); an empty hand lifts the one there.
auto ClientSession::trade_grid_click(int mouse_x, int mouse_y) -> void {
        const auto& grid = scene->layouts().trade_layout[1];
        if (!net_game) {
            if (held) {
                const auto [column, row] = held_grid_cell(*scene, grid, *held, mouse_x, mouse_y);
                send(cmd::ToGrid{ d2d::d2s::item_panel::kTrade, column, row });
                return;
            }
            for (const auto& item : character.items) {
                if (item.location != d2d::d2s::item_location::kStored || item.panel != d2d::d2s::item_panel::kTrade) continue;
                const auto box = grid_rect(*scene, grid, item);
                if (mouse_x >= box[0] && mouse_x < box[0] + box[2] && mouse_y >= box[1] && mouse_y < box[1] + box[3]) { send(cmd::ToCursor{ item.id }); return; }
            }
            return;
        }
        if (!hero.held) return;
        const auto [column, row] = held_grid_cell(*scene, grid, *hero.held, mouse_x, mouse_y);
        trade_offer(column, row);
    }

// The request's box, or the window.
auto ClientSession::draw_player_trade(const Canvas& framebuffer, int mouse_x, int mouse_y) -> void {
        const int state = trade_state();
        if (state == 0 || touch_barter().shown() || touch_trade_ask().window.shown()) return;   // by touch, drawn elsewhere
        std::vector<d2d::d2s::Item> theirs, ours;
        if (net_game) {
            for (const auto& [id, stocked] : net_game->store_items) {
                theirs.push_back(stocked);
                theirs.back().location = d2d::d2s::item_location::kStored;
                theirs.back().panel = kTheirOfferPanel;
            }
            ours = net_game->trade.ours;
        } else {
            theirs = lan_trade_items(view.trade.theirs, kTheirOfferPanel);
            ours = lan_trade_items(character.items, kOurOfferPanel);
        }
        draw_trade(framebuffer, *scene, state, trade_partner(), character.name, theirs, ours, offered_gold(false),
                   offered_gold(true), nullptr, mouse_x, mouse_y, nullptr, character.header.active_difficulty());
    }

}  // namespace d2d::client
