#include "boardeffects.h"

#include "configuration.h"
#include "game/player.h"
#include "ui/theme.h"

#include <algorithm>

namespace app::graphic {
	namespace {
		constexpr float TrailDuration = 0.12f;
		constexpr float FlashDuration = 0.10f;
		constexpr int MaxParticles = 100;

		ImU32 fade(ImU32 color, float opacity) {
			return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(255.f * opacity) << IM_COL32_A_SHIFT);
		}
	}

	void BoardEffects::reset() {
		dropStartRow_ = 0;
		clearedRows_ = 0;
		trail_.reset();
		flashes_.clear();
		particles_.clear();
		random_.seed();
	}

	void BoardEffects::beginDrop(const tetris::Block& block) {
		dropStartRow_ = block.getLowestRow();
	}

	void BoardEffects::finishDrop(const tetris::Block& block) {
		const int distance = dropStartRow_ - block.getLowestRow();
		if (distance > 0 && Configuration::getInstance().getBoardEffects().hardDropTrails) {
			trail_ = Trail{block, distance, TrailDuration};
		}
	}

	void BoardEffects::clearRow(const game::Player& player, int row) {
		// Earlier rows in this lock have already been erased by the engine.
		const float y = static_cast<float>(row + clearedRows_++);
		const auto effects = Configuration::getInstance().getBoardEffects();
		if (effects.lineClearFlashes) {
			flashes_.push_back({y, FlashDuration});
		}
		if (!effects.lineClearParticles) {
			return;
		}

		std::uniform_real_distribution<float> unit{0.f, 1.f};
		for (int x = 0; x < player.getColumns(); ++x) {
			const auto color = ui::theme::blockColor(player.getBlockType(x, row)).toImU32();
			for (int i = 0; i < 2 && particles_.size() < MaxParticles; ++i) {
				particles_.push_back({
					{x + unit(random_), y + 0.5f},
					{10.f * unit(random_) - 5.f, 4.f + 6.f * unit(random_)},
					color, 0.3f + 0.2f * unit(random_)
				});
			}
		}
	}

	void BoardEffects::finishLock() {
		clearedRows_ = 0;
	}

	void BoardEffects::draw(glm::vec2 origin, glm::vec2 size, float squareSize, float deltaTime) {
		if (!trail_ && flashes_.empty() && particles_.empty()) {
			return;
		}
		auto* list = ImGui::GetWindowDrawList();
		list->PushClipRect(origin, origin + size, true);
		const auto screen = [&](glm::vec2 cell) {
			return origin + glm::vec2{cell.x * squareSize, size.y - cell.y * squareSize};
		};

		if (trail_) {
			const auto& block = trail_->block;
			const float life = trail_->remaining / TrailDuration;
			const auto color = ui::theme::blockColor(block.getBlockType()).toImU32();
			for (const auto& square : block) {
				// One streak per column, ending at the top edge of the piece.
				if (std::ranges::any_of(block, [&](const auto& other) {
					return other.column == square.column && other.row > square.row;
				})) {
					continue;
				}
				const auto end = screen({square.column + 0.5f, square.row + 1.f});
				const glm::vec2 halfWidth{0.44f * squareSize, 0.f};
				const auto start = end - glm::vec2{0.f, squareSize * trail_->distance * life};
				const auto bright = fade(color, 0.7f * life);
				list->AddRectFilledMultiColor(start - halfWidth, end + halfWidth,
					fade(color, 0.f), fade(color, 0.f), bright, bright);
			}
			trail_->remaining -= deltaTime;
			if (trail_->remaining <= 0.f) {
				trail_.reset();
			}
		}

		for (auto& flash : flashes_) {
			const auto bottom = screen({0.f, flash.row});
			list->AddRectFilled(bottom - glm::vec2{0.f, squareSize}, bottom + glm::vec2{size.x, 0.f},
				fade(IM_COL32_WHITE, 0.75f * flash.remaining / FlashDuration));
			flash.remaining -= deltaTime;
		}
		for (auto& particle : particles_) {
			const auto center = screen(particle.position);
			const float life = std::min(1.f, particle.remaining * 4.f);
			const glm::vec2 radius{squareSize * 0.09f * life};
			list->AddRectFilled(center - radius, center + radius, fade(particle.color, life));
			particle.position += particle.velocity * deltaTime;
			particle.velocity.y -= 32.f * deltaTime;
			particle.remaining -= deltaTime;
		}
		const auto expired = [](const auto& effect) { return effect.remaining <= 0.f; };
		std::erase_if(flashes_, expired);
		std::erase_if(particles_, expired);
		list->PopClipRect();
	}
}
