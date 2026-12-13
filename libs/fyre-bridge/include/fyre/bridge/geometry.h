#pragma once

#include "fyre/bridge/types.h"

#include <QString>

#include <cstddef>
#include <optional>

struct crane_geometry;

namespace fyre::bridge {

class GeometrySnapshot {
public:
    GeometrySnapshot();
    ~GeometrySnapshot();

    GeometrySnapshot(const GeometrySnapshot&) = delete;
    GeometrySnapshot& operator=(const GeometrySnapshot&) = delete;

    GeometrySnapshot(GeometrySnapshot&& other) noexcept;
    GeometrySnapshot& operator=(GeometrySnapshot&& other) noexcept;

    void reset();

    void updateNode(
        NodeId nodeId,
        const Rect& frame,
        bool isRendered,
        qint64 zOrder = 0,
        std::optional<ScrollMetrics> scroll = std::nullopt,
        std::optional<QString> renderedText = std::nullopt);

    void updateScroll(NodeId nodeId, const ScrollMetrics& metrics);
    void removeNode(NodeId nodeId);

    void updateViewport(const ViewportMetrics& viewport);
    [[nodiscard]] ViewportMetrics viewport() const;

    [[nodiscard]] std::optional<NodeId> hitTest(double x, double y) const;
    [[nodiscard]] std::optional<Rect> layoutBox(NodeId nodeId) const;
    [[nodiscard]] bool isRendered(NodeId nodeId) const;
    [[nodiscard]] std::optional<ScrollMetrics> scrollMetrics(NodeId nodeId) const;
    [[nodiscard]] std::optional<QString> renderedText(NodeId nodeId) const;
    [[nodiscard]] std::size_t trackedCount() const;

private:
    crane_geometry* m_handle = nullptr;
};

} // namespace fyre::bridge
