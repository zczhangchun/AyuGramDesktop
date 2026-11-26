/*
Custom inline pasted images strip for AyuGram Desktop macOS UX.
*/
#pragma once

#include "ui/chat/attach/attach_prepare.h"
#include "ui/chat/attach/attach_send_files_way.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "styles/style_chat.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QWheelEvent>

namespace HistoryView::Controls {

class InlineImagesStrip final : public Ui::RpWidget {
public:
	explicit InlineImagesStrip(QWidget *parent)
	: Ui::RpWidget(parent) {
		setMouseTracking(true);
		hide();
	}

	[[nodiscard]] bool canAcceptPaste(const Ui::PreparedList &list) const {
		if (list.error != Ui::PreparedList::Error::None
			|| list.files.empty()
			|| !list.filesToProcess.empty()
			|| list.overrideSendImagesAsPhotos == false) {
			return false;
		}
		for (const auto &file : list.files) {
			if (file.type != Ui::PreparedFile::Type::Photo
				|| file.preview.isNull()) {
				return false;
			}
		}
		return true;
	}

	bool addImages(Ui::PreparedList &list) {
		if (!canAcceptPaste(list)) {
			return false;
		}
		if (int(_files.size()) + int(list.files.size()) > Ui::MaxAlbumItems()) {
			return false;
		}
		for (auto &file : list.files) {
			_thumbs.push_back(makeThumbnail(file.preview));
			_files.push_back(std::move(file));
		}
		list.files.clear();
		clampScroll();
		show();
		raise();
		update();
		_changed.fire({});
		return true;
	}

	[[nodiscard]] bool empty() const {
		return _files.empty();
	}

	[[nodiscard]] int count() const {
		return int(_files.size());
	}

	[[nodiscard]] int desiredHeight() const {
		return _files.empty() ? 0 : style::ConvertScale(82);
	}

	void clear() {
		if (_files.empty()) {
			return;
		}
		_files.clear();
		_thumbs.clear();
		_scrollX = 0;
		_hoveredClose = -1;
		hide();
		_changed.fire({});
	}

	[[nodiscard]] std::shared_ptr<Ui::PreparedBundle> takeBundle(
			TextWithTags &&caption) {
		if (_files.empty()) {
			return nullptr;
		}
		Ui::PreparedList list;
		list.files = std::move(_files);
		_files.clear();
		_thumbs.clear();
		_scrollX = 0;
		_hoveredClose = -1;
		hide();
		_changed.fire({});

		auto way = Ui::SendFilesWay();
		way.setGroupFiles(true);
		way.setSendImagesAsPhotos(true);
		auto groups = Ui::DivideByGroups(std::move(list), way, false);
		auto bundle = Ui::PrepareFilesBundle(std::move(groups), way, false);
		if (bundle && !bundle->groups.empty() && !caption.text.isEmpty()) {
			auto &group = bundle->groups.back();
			if (!group.list.files.empty()) {
				group.list.files.front().caption = std::move(caption);
			}
		}
		return bundle;
	}

	[[nodiscard]] rpl::producer<> changed() const {
		return _changed.events();
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		p.fillRect(rect(), st::historyComposeAreaBg);
		p.fillRect(0, 0, width(), st::lineWidth, st::shadowFg);

		const auto radius = style::ConvertScale(8);
		const auto closeSize = style::ConvertScale(18);
		for (auto i = 0; i < int(_thumbs.size()); ++i) {
			const auto r = thumbRect(i);
			if (r.right() < 0 || r.left() > width()) {
				continue;
			}
			{
				PainterHighQualityEnabler hq(p);
				QPainterPath clip;
				clip.addRoundedRect(r, radius, radius);
				p.save();
				p.setClipPath(clip);
				p.drawPixmap(r, _thumbs[i]);
				p.restore();

				p.setPen(QPen(QColor(128, 128, 128, 55), 1.));
				p.setBrush(Qt::NoBrush);
				p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
			}

			const auto closeR = closeRect(r);
			{
				PainterHighQualityEnabler hq(p);
				p.setPen(Qt::NoPen);
				p.setBrush((_hoveredClose == i)
					? QColor(20, 20, 20, 225)
					: QColor(30, 30, 30, 175));
				p.drawEllipse(closeR);

				const auto cx = closeR.center().x() + 0.5;
				const auto cy = closeR.center().y() + 0.5;
				const auto arm = closeSize * 0.22;
				QPen pen(Qt::white, style::ConvertScaleExact(1.5));
				pen.setCapStyle(Qt::RoundCap);
				p.setPen(pen);
				p.drawLine(QPointF(cx - arm, cy - arm), QPointF(cx + arm, cy + arm));
				p.drawLine(QPointF(cx + arm, cy - arm), QPointF(cx - arm, cy + arm));
			}
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto hit = hitCloseIndex(e->pos());
		if (_hoveredClose != hit) {
			_hoveredClose = hit;
			setCursor((hit >= 0) ? style::cur_pointer : style::cur_default);
			update();
		}
	}

	void leaveEventHook(QEvent *e) override {
		if (_hoveredClose != -1) {
			_hoveredClose = -1;
			setCursor(style::cur_default);
			update();
		}
		Ui::RpWidget::leaveEventHook(e);
	}

	void mousePressEvent(QMouseEvent *e) override {
		if (e->button() != Qt::LeftButton) {
			return;
		}
		const auto hit = hitCloseIndex(e->pos());
		if (hit >= 0 && hit < int(_files.size())) {
			_files.erase(_files.begin() + hit);
			_thumbs.erase(_thumbs.begin() + hit);
			_hoveredClose = -1;
			clampScroll();
			if (_files.empty()) {
				hide();
			} else {
				update();
			}
			_changed.fire({});
		}
	}

	void wheelEvent(QWheelEvent *e) override {
		const auto maxS = maxScroll();
		if (maxS <= 0) {
			Ui::RpWidget::wheelEvent(e);
			return;
		}
		const auto delta = e->pixelDelta().x()
			? e->pixelDelta().x()
			: e->pixelDelta().y()
			? e->pixelDelta().y()
			: (e->angleDelta().x() ? e->angleDelta().x() : e->angleDelta().y());
		_scrollX = std::clamp(_scrollX - delta, 0, maxS);
		update();
		e->accept();
	}

	void resizeEvent(QResizeEvent *e) override {
		clampScroll();
		Ui::RpWidget::resizeEvent(e);
	}

private:
	[[nodiscard]] QRect thumbRect(int index) const {
		const auto padLeft = style::ConvertScale(12);
		const auto padTop = style::ConvertScale(10);
		const auto side = style::ConvertScale(64);
		const auto gap = style::ConvertScale(10);
		return QRect(
			padLeft + index * (side + gap) - _scrollX,
			padTop,
			side,
			side);
	}

	[[nodiscard]] QRect closeRect(const QRect &thumb) const {
		const auto closeSize = style::ConvertScale(18);
		const auto inset = style::ConvertScale(4);
		return QRect(
			thumb.right() - closeSize + inset,
			thumb.top() - inset,
			closeSize,
			closeSize);
	}

	[[nodiscard]] int hitCloseIndex(QPoint pos) const {
		for (auto i = 0; i < int(_thumbs.size()); ++i) {
			if (closeRect(thumbRect(i)).marginsAdded(QMargins(3, 3, 3, 3)).contains(pos)) {
				return i;
			}
		}
		return -1;
	}

	[[nodiscard]] int maxScroll() const {
		if (_thumbs.empty()) {
			return 0;
		}
		const auto padLeft = style::ConvertScale(12);
		const auto side = style::ConvertScale(64);
		const auto gap = style::ConvertScale(10);
		const auto totalW = padLeft * 2 + int(_thumbs.size()) * side + (int(_thumbs.size()) - 1) * gap;
		return std::max(0, totalW - width());
	}

	void clampScroll() {
		_scrollX = std::clamp(_scrollX, 0, maxScroll());
	}

	[[nodiscard]] QPixmap makeThumbnail(const QImage &src) const {
		const auto ratio = style::DevicePixelRatio();
		const auto side = style::ConvertScale(64) * ratio;
		auto scaled = src.scaled(
			QSize(side, side),
			Qt::KeepAspectRatioByExpanding,
			Qt::SmoothTransformation);
		const auto x = std::max(0, (scaled.width() - side) / 2);
		const auto y = std::max(0, (scaled.height() - side) / 2);
		auto cropped = scaled.copy(x, y, std::min(side, scaled.width()), std::min(side, scaled.height()));
		cropped.setDevicePixelRatio(ratio);
		return QPixmap::fromImage(std::move(cropped));
	}

	std::vector<Ui::PreparedFile> _files;
	std::vector<QPixmap> _thumbs;
	int _scrollX = 0;
	int _hoveredClose = -1;
	rpl::event_stream<> _changed;

};

} // namespace HistoryView::Controls
