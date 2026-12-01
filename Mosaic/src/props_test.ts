import { strict as assert } from "node:assert";
import { type SpriteSequence, type Placement } from "./document.ts";
import { clampPropPoint, hitProp, mapPoint, mapPixels, propsInBox, groupMoveDelta, propImageRect, placementImageRect, scaleHandles, hitScaleHandle } from "./props.ts";

const asset: SpriteSequence = { kind: "prop", id: "assets/props/stone.png", label: "stone.png",
    blob: new Blob(), url: "", width: 80, height: 20, image: {} as CanvasImageSource,
        srcRect: { x: 0, y: 0, w: 80, h: 20 },
        pivotX: 0.5, pivotY: 0.5, collisionRects: [] };
const prop: Placement = { id: 0, definition: { kind: "prop" as const, name: "Stone", scale: 1, sprite: { name: "Stone", sequences: [asset] } }, x: 100 / 64, y: -200 / 64, rotation: 90 };

Deno.test("prop picking respects rotation, native rectangular bounds and placement order", () => {
    assert.equal(hitProp([prop], 100 / 64, -235 / 64), prop);
    assert.equal(hitProp([prop], 135 / 64, -200 / 64), null);
    assert.equal(hitProp([prop], 100 / 64, -241 / 64), null);
    const upper = { ...prop, id: 1, rotation: 0 };
    assert.equal(hitProp([prop, upper], 100 / 64, -200 / 64), upper);
    assert.equal(hitProp([prop, upper], 100 / 64, -230 / 64), prop);
    assert.equal(hitProp([], 100 / 64, -200 / 64), null);
    const diagonal = { ...prop, rotation: 45 };
    assert.equal(hitProp([diagonal], 120 / 64, -220 / 64), diagonal);
    assert.equal(hitProp([diagonal], 120 / 64, -180 / 64), null);
});

Deno.test("picking follows scaled rectangles rotated about non-center pivots", () => {
    // A bottom-left pivot at (0, 0), scaled to 160 by 40 pixels and rotated clockwise 90 degrees.
    // Its world rectangle extends right by 40 pixels and down by 160 pixels from the fixed pivot.
    const anchored = { ...prop, x: 0, y: 0, definition: { kind: "prop" as const, name: "Stone", scale: 2, sprite: { name: "Stone", sequences: [{ ...asset, pivotX: 0, pivotY: 1 }] } } };
    assert.equal(hitProp([anchored], 20 / 64, -80 / 64), anchored);
    assert.equal(hitProp([anchored], -1 / 64, -80 / 64), null);
    assert.equal(hitProp([anchored], 41 / 64, -80 / 64), null);
    assert.equal(hitProp([anchored], 20 / 64, 1 / 64), null);
    assert.equal(hitProp([anchored], 20 / 64, -161 / 64), null);
    const small = { ...anchored, rotation: 0, definition: { kind: "prop" as const, name: "Stone", scale: 0.25, sprite: { name: "Stone", sequences: [{ ...asset, pivotX: 1, pivotY: 0 }] } } };
    assert.equal(hitProp([small], -10 / 64, -2 / 64), small);
    assert.equal(hitProp([small], 1 / 64, -2 / 64), null);
    assert.equal(hitProp([small], -21 / 64, -2 / 64), null);
    assert.equal(hitProp([small], -10 / 64, -6 / 64), null);
    assert.deepEqual(propsInBox([anchored], { start: { x: -0.01, y: -0.01 }, end: { x: 0.01, y: 0.01 } }), [prop.id]);
});

Deno.test("external pivots preserve scaled bounds and rotated picking", () => {
    const sequence = { ...asset, pivotX: -0.5, pivotY: 1.5 };
    const placed = { ...prop, x: 0, y: 0, rotation: 90,
        definition: { ...prop.definition, scale: 2, sprite: { name: "External", sequences: [sequence] } } };
    assert.deepEqual(placementImageRect(placed), { x: 80, y: -60, width: 160, height: 40 });
    // Rotated artwork occupies X [20, 60], Y [80, 240] in screen pixels.
    assert.equal(hitProp([placed], 40 / 64, -160 / 64), placed);
    assert.equal(hitProp([placed], 0, 0), null);
    for(const [x, y] of [[19, 160], [61, 160], [40, 79], [40, 241]])
    {
        assert.equal(hitProp([placed], x / 64, -y / 64), null);
    }
    assert.equal(scaleHandles(placed).length, 4);
});

Deno.test("pointer conversion matches centered Y-up cells and reverses the drawing transform", () => {
    for(const size of [2, 4, 64, 512])
    {
        for(const zoom of [1 / 16, 0.25, 1, 4])
        {
            const pixels = size * 64;
            const bounds = { left: -30, top: 20, width: pixels * zoom, height: pixels * zoom };
            for(const point of [{ x: -size / 2, y: size / 2 }, { x: 0, y: 0 },
                { x: size / 2, y: -size / 2 }, { x: -0.5, y: 0.5 }])
            {
                const drawn = mapPixels(point, size);
                assert.deepEqual(mapPoint(bounds.left + drawn.x * zoom, bounds.top + drawn.y * zoom, bounds, size), point);
            }
            assert.deepEqual(mapPoint(bounds.left, bounds.top, bounds, size), { x: -size / 2, y: size / 2 });
            assert.deepEqual(mapPixels({ x: 0, y: 0 }, size), { x: pixels / 2, y: pixels / 2 });
        }
        assert.deepEqual(clampPropPoint(-size, size, size), { x: -size / 2, y: size / 2 });
        assert.deepEqual(clampPropPoint(size, -size, size), { x: size / 2, y: -size / 2 });
    }
});

Deno.test("box selection includes centered coordinates in either drag direction", () => {
    const props = [{ ...prop, x: -1, y: -2 }, { ...prop, id: 1, x: 0, y: 0 }, { ...prop, id: 2, x: 2.01, y: 1 }];
    const start = { x: -1, y: -2 }, end = { x: 2, y: 2 };
    assert.deepEqual(propsInBox(props, { start, end }), [0, 1]);
    assert.deepEqual(propsInBox(props, { start: end, end: start }), [0, 1]);
    assert.deepEqual(propsInBox([], { start, end }), []);
});

Deno.test("group translations clamp on all four centered boundaries without deforming the group", () => {
    const points = [{ x: -31.5, y: -31 }, { x: 31, y: 31.5 }];
    assert.deepEqual(groupMoveDelta(points, -10, -10, 64), { x: -0.5, y: -1 });
    assert.deepEqual(groupMoveDelta(points, 10, 10, 64), { x: 1, y: 0.5 });
    assert.deepEqual(groupMoveDelta(points, 0.125, -0.25, 64), { x: 0.125, y: -0.25 });
    assert.deepEqual(groupMoveDelta([], 2, 2, 64), { x: 0, y: 0 });
    assert.deepEqual(groupMoveDelta(points, 0, 0, 64), { x: 0, y: 0 });
});

Deno.test("cropped sprite picking uses crop dimensions with scaled non-center pivots and rotation", () => {
    const cropped = { ...prop, x: 0, y: 0, rotation: 90,
        definition: { kind: "prop" as const, name: "Stone", scale: 2, sprite: { name: "Stone", sequences: [{ ...asset, srcRect: { x: 30, y: 4, w: 40, h: 10 }, pivotX: 0.25, pivotY: 1 }] } } };
    assert.deepEqual(placementImageRect(cropped), { x: -20, y: -20, width: 80, height: 20 });
    // After rotation, the crop covers X [0, 20] and Y [-20, 60] in Y-down pixels.
    assert.equal(hitProp([cropped], 10 / 64, -30 / 64), cropped);
    for(const [x, y] of [[-1, 30], [21, 30], [10, -21], [10, 61]])
    {
        assert.equal(hitProp([cropped], x / 64, -y / 64), null);
    }
    // Moving the source rectangle within the texture does not move the sprite or its pivot.
    const moved = { ...cropped, definition: { kind: "prop" as const, name: "Stone", scale: 2, sprite: { name: "Stone", sequences: [{ ...cropped.definition.sprite.sequences[0], srcRect: { ...cropped.definition.sprite.sequences[0].srcRect, x: 0, y: 0 } }] } } };
    assert.deepEqual(placementImageRect(moved), placementImageRect(cropped));
    assert.equal(hitProp([moved], 10 / 64, -30 / 64), moved);
});

Deno.test("sequence picking and bounds use one frame while omitted size uses the full crop", () => {
    const sequence = { ...asset, srcRect: { x: 8, y: 2, w: 60, h: 16 }, size: { w: 12, h: 8 },
        pivotX: 0.5, pivotY: 1 };
    const placed = { ...prop, definition: { kind: "prop" as const, name: "Stone", scale: 2, sprite: { name: "Stone", sequences: [sequence, asset] } }, x: 0, y: 0, rotation: 0 };
    assert.deepEqual(propImageRect(sequence, placed.definition.scale), { x: -12, y: -16, width: 24, height: 16 });
    assert.equal(hitProp([placed], 10 / 64, 8 / 64), placed);
    assert.equal(hitProp([placed], 13 / 64, 8 / 64), null);
    assert.deepEqual(propImageRect({ ...sequence, size: undefined }, placed.definition.scale), { x: -60, y: -32, width: 120, height: 32 });
});

Deno.test("absolute overrides drive rotated picking and fixed-screen-size handles", () => {
    const sequence = { ...asset, pivotX: 0, pivotY: 1 };
    const instance = { ...prop, x: 0, y: 0, scale: 0.5,
        definition: { ...prop.definition, scale: 0.25, sprite: { name: "Scaled", sequences: [sequence] } } };
    assert.deepEqual(placementImageRect(instance), { x: -0, y: -10, width: 40, height: 10 });
    assert.equal(hitProp([instance], 5 / 64, -30 / 64), instance);
    assert.equal(hitProp([instance], 11 / 64, -30 / 64), null);
    const handles = scaleHandles(instance);
    assert.equal(handles.length, 3);
    assert(!handles.some((handle) => handle.x === 0 && handle.y === 0));
    for(const zoom of [0.0625, 1, 4])
    {
        const handle = handles[1];
        assert(hitScaleHandle(instance, { x: handle.x + 6 / (64 * zoom), y: handle.y }, zoom));
        assert.equal(hitScaleHandle(instance, { x: handle.x + 8 / (64 * zoom), y: handle.y - 8 / (64 * zoom) }, zoom), null);
    }
});

Deno.test("scale cursors follow corner bisectors through rotation independently of pivot and aspect ratio", () => {
    const expected = [
        [0, ["nwse-resize", "nesw-resize", "nwse-resize", "nesw-resize"]],
        [45, ["ns-resize", "ew-resize", "ns-resize", "ew-resize"]],
        [90, ["nesw-resize", "nwse-resize", "nesw-resize", "nwse-resize"]],
        [135, ["ew-resize", "ns-resize", "ew-resize", "ns-resize"]],
        [180, ["nwse-resize", "nesw-resize", "nwse-resize", "nesw-resize"]],
        [359, ["nwse-resize", "nesw-resize", "nwse-resize", "nesw-resize"]]
    ] as const;
    for(const [rotation, cursors] of expected)
    {
        const instance = { ...prop, rotation };
        const handles = scaleHandles(instance);
        assert.deepEqual(handles.map((handle) => handle.cursor), cursors);
        for(const handle of handles)
        {
            assert.equal(hitScaleHandle(instance, handle, 4)?.cursor, handle.cursor);
        }
        const anchored = { ...instance, definition: { ...instance.definition,
            sprite: { name: "Anchored", sequences: [{ ...asset, pivotX: 0, pivotY: 0 }] } } };
        // Removing the pivot corner must not swap the other corners' cursors.
        assert.deepEqual(scaleHandles(anchored).map((handle) => handle.cursor), cursors.slice(1));
    }
});

Deno.test("types sharing a sprite have independent inherited scales and absolute overrides", () => {
    const small = { ...prop, definition: { ...prop.definition, scale: 0.25 } };
    const large = { ...prop, definition: { kind: "actor" as const, name: "Large", class: "Tombstone",
        sprite: prop.definition.sprite, scale: 2 } };
    assert.equal(placementImageRect(small).width, 20);
    assert.equal(placementImageRect(large).width, 160);
    assert.equal(placementImageRect({ ...small, scale: 0.5 }).width, 40);
    assert.equal(placementImageRect({ ...large, scale: 0.5 }).width, 40);
});
