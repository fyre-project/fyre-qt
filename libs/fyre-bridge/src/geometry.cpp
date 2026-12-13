#include "fyre/bridge/geometry.h"

#include "crane_mock.h"
#include "crane_wire_codec.h"

namespace fyre::bridge {

GeometrySnapshot::GeometrySnapshot()
    : m_handle(crane_geometry_create()) {}

GeometrySnapshot::~GeometrySnapshot() {
    if (m_handle != nullptr) {
        crane_geometry_destroy(m_handle);
        m_handle = nullptr;
    }
}

GeometrySnapshot::GeometrySnapshot(GeometrySnapshot&& other) noexcept
    : m_handle(other.m_handle) {
    other.m_handle = nullptr;
}

GeometrySnapshot& GeometrySnapshot::operator=(GeometrySnapshot&& other) noexcept {
    if (this != &other) {
        if (m_handle != nullptr) {
            crane_geometry_destroy(m_handle);
        }
        m_handle = other.m_handle;
        other.m_handle = nullptr;
    }
    return *this;
}

void GeometrySnapshot::reset() {
    if (m_handle != nullptr) {
        crane_geometry_reset(m_handle);
    }
}

void GeometrySnapshot::updateNode(
    NodeId nodeId,
    const Rect& frame,
    bool isRendered,
    qint64 zOrder,
    std::optional<ScrollMetrics> scroll,
    std::optional<QString> renderedText) {
    if (m_handle == nullptr) {
        return;
    }
    const crane_rect_t cRect{frame.x, frame.y, frame.width, frame.height};
    crane_scroll_metrics_t cScroll{};
    if (scroll.has_value()) {
        cScroll.offset_x = scroll->offsetX;
        cScroll.offset_y = scroll->offsetY;
        cScroll.content_width = scroll->contentWidth;
        cScroll.content_height = scroll->contentHeight;
        cScroll.viewport_width = scroll->viewportWidth;
        cScroll.viewport_height = scroll->viewportHeight;
    }
    const QByteArray textUtf8 = renderedText.has_value() ? renderedText->toUtf8() : QByteArray{};
    crane_geometry_update_node(
        m_handle,
        nodeId,
        cRect,
        isRendered,
        zOrder,
        scroll.has_value(),
        cScroll,
        renderedText.has_value(),
        detail::asCraneBytes(textUtf8));
}

void GeometrySnapshot::updateScroll(NodeId nodeId, const ScrollMetrics& metrics) {
    if (m_handle == nullptr) {
        return;
    }
    const crane_scroll_metrics_t cScroll{
        metrics.offsetX,
        metrics.offsetY,
        metrics.contentWidth,
        metrics.contentHeight,
        metrics.viewportWidth,
        metrics.viewportHeight,
    };
    crane_geometry_update_scroll(m_handle, nodeId, cScroll);
}

void GeometrySnapshot::removeNode(NodeId nodeId) {
    if (m_handle != nullptr) {
        crane_geometry_remove_node(m_handle, nodeId);
    }
}

void GeometrySnapshot::updateViewport(const ViewportMetrics& viewport) {
    if (m_handle == nullptr) {
        return;
    }
    const crane_viewport_metrics_t cVp{
        viewport.width,
        viewport.height,
        viewport.scaleFactor,
        viewport.refreshRateHz,
    };
    crane_geometry_update_viewport(m_handle, cVp);
}

ViewportMetrics GeometrySnapshot::viewport() const {
    if (m_handle == nullptr) {
        return {};
    }
    const crane_viewport_metrics_t cVp = crane_geometry_get_viewport(m_handle);
    return ViewportMetrics{cVp.width, cVp.height, cVp.scale_factor, cVp.refresh_rate_hz};
}

std::optional<NodeId> GeometrySnapshot::hitTest(double x, double y) const {
    if (m_handle == nullptr) {
        return std::nullopt;
    }
    crane_node_id outId = 0;
    if (!crane_geometry_hit_test(m_handle, x, y, &outId)) {
        return std::nullopt;
    }
    return static_cast<NodeId>(outId);
}

std::optional<Rect> GeometrySnapshot::layoutBox(NodeId nodeId) const {
    if (m_handle == nullptr) {
        return std::nullopt;
    }
    crane_rect_t outRect{};
    if (!crane_geometry_get_layout_box(m_handle, nodeId, &outRect)) {
        return std::nullopt;
    }
    return Rect{outRect.x, outRect.y, outRect.width, outRect.height};
}

bool GeometrySnapshot::isRendered(NodeId nodeId) const {
    if (m_handle == nullptr) {
        return false;
    }
    return crane_geometry_is_rendered(m_handle, nodeId);
}

std::optional<ScrollMetrics> GeometrySnapshot::scrollMetrics(NodeId nodeId) const {
    if (m_handle == nullptr) {
        return std::nullopt;
    }
    crane_scroll_metrics_t out{};
    if (!crane_geometry_get_scroll(m_handle, nodeId, &out)) {
        return std::nullopt;
    }
    return ScrollMetrics{
        out.offset_x,
        out.offset_y,
        out.content_width,
        out.content_height,
        out.viewport_width,
        out.viewport_height,
    };
}

std::optional<QString> GeometrySnapshot::renderedText(NodeId nodeId) const {
    if (m_handle == nullptr) {
        return std::nullopt;
    }
    detail::OwnedCraneBytes out;
    if (!crane_geometry_get_rendered_text(m_handle, nodeId, out.outPtr())) {
        return std::nullopt;
    }
    return out.toQString();
}

std::size_t GeometrySnapshot::trackedCount() const {
    if (m_handle == nullptr) {
        return 0;
    }
    return crane_geometry_tracked_count(m_handle);
}

} // namespace fyre::bridge
