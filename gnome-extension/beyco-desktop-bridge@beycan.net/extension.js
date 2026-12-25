// SPDX-License-Identifier: MIT
// Beyco Desktop Wallpaper Bridge for GNOME Shell 46-50 (Wayland / Mutter)
//
// Directly manages the real BeycoCanvas Meta.Window & MetaWindowActor (no Clutter.Clone),
// placing it immediately above Main.layoutManager._backgroundGroup and below Desktop Icons NG
// and all normal windows. Moving the real window avoids Mutter occlusion-culling offset
// artifacts around normal window drop shadows and guarantees reliable multi-monitor switching.

import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';

import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {Workspace} from 'resource:///org/gnome/shell/ui/workspace.js';

const BEYCO_TITLE_PREFIX = 'BeycoCanvas';
const BRIDGE_DBUS_NAME = 'net.beycan.BeycoBridge';

function isBeycoWindow(metaWindow) {
    if (!metaWindow)
        return false;
    const title = metaWindow.get_title();
    return typeof title === 'string' && title.startsWith(BEYCO_TITLE_PREFIX);
}

// Parses "BeycoCanvas:x,y,w,h" (or legacy "BeycoCanvas:idx") into target monitor rect.
function resolveTargetRect(metaWindow) {
    const monitors = Main.layoutManager.monitors;
    if (!monitors || monitors.length === 0)
        return null;

    const title = metaWindow?.get_title() ?? '';
    const colon = title.indexOf(':');
    if (colon >= 0) {
        const payload = title.substring(colon + 1).trim();
        const parts = payload.split(',').map(p => parseInt(p.trim(), 10));
        if (parts.length === 4 && parts.every(n => !Number.isNaN(n))) {
            const [tx, ty, tw, th] = parts;
            // Match exact Mutter monitor if available, otherwise use requested coords
            for (const mon of monitors) {
                if (mon.x === tx && mon.y === ty)
                    return {x: mon.x, y: mon.y, width: mon.width, height: mon.height};
            }
            return {x: tx, y: ty, width: tw, height: th};
        }
        if (parts.length === 1 && !Number.isNaN(parts[0])) {
            const idx = Math.max(0, Math.min(parts[0], monitors.length - 1));
            const mon = monitors[idx];
            return {x: mon.x, y: mon.y, width: mon.width, height: mon.height};
        }
    }

    const primary = monitors[0];
    return {x: primary.x, y: primary.y, width: primary.width, height: primary.height};
}

export default class BeycoDesktopBridge extends Extension {
    enable() {
        this._managed = new Map();
        this._trackedWindows = new Map();
        this._signals = [];
        this._dbusOwnerId = 0;

        // Expose session D-Bus service name so Beyco enables Wallpaper Bridge mode automatically
        this._dbusOwnerId = Gio.bus_own_name(
            Gio.BusType.SESSION,
            BRIDGE_DBUS_NAME,
            Gio.BusNameOwnerFlags.NONE,
            null,
            null,
            null
        );

        // Hide BeycoCanvas from Overview and Alt+Tab window switcher
        this._origIsOverviewWindow = Workspace.prototype._isOverviewWindow;
        const origOverview = this._origIsOverviewWindow;
        Workspace.prototype._isOverviewWindow = function (win) {
            const metaWin = win?.metaWindow ?? win;
            if (isBeycoWindow(metaWin))
                return false;
            return origOverview.call(this, win);
        };

        this._origGetTabList = Meta.Display.prototype.get_tab_list;
        const origTabList = this._origGetTabList;
        Meta.Display.prototype.get_tab_list = function (type, workspace) {
            const list = origTabList.call(this, type, workspace);
            return list.filter(w => !isBeycoWindow(w));
        };

        this._signals.push([
            global.display,
            global.display.connect('window-created', (_d, win) => this._watchWindow(win)),
        ]);
        this._signals.push([
            global.display,
            global.display.connect('restacked', () => this._restackAll()),
        ]);
        this._signals.push([
            global.window_manager,
            global.window_manager.connect('map', (_wm, actor) => {
                if (actor?.meta_window)
                    this._watchWindow(actor.meta_window);
            }),
        ]);
        this._signals.push([
            Main.layoutManager,
            Main.layoutManager.connect('monitors-changed', () => this._relayoutAll()),
        ]);

        for (const actor of global.get_window_actors()) {
            if (actor?.meta_window)
                this._watchWindow(actor.meta_window);
        }

        console.log('[BeycoBridge] Enabled (direct MetaWindowActor mode)');
    }

    disable() {
        if (this._origIsOverviewWindow) {
            Workspace.prototype._isOverviewWindow = this._origIsOverviewWindow;
            this._origIsOverviewWindow = null;
        }
        if (this._origGetTabList) {
            Meta.Display.prototype.get_tab_list = this._origGetTabList;
            this._origGetTabList = null;
        }

        for (const [obj, id] of this._signals) {
            try {
                obj.disconnect(id);
            } catch (_e) {
                // Ignore
            }
        }
        this._signals = [];

        for (const win of Array.from(this._managed.keys()))
            this._unmanageWindow(win);
        this._managed.clear();

        for (const [win, ids] of this._trackedWindows.entries()) {
            for (const id of ids) {
                try {
                    win.disconnect(id);
                } catch (_e) {
                    // Ignore
                }
            }
        }
        this._trackedWindows.clear();

        if (this._dbusOwnerId) {
            Gio.bus_unown_name(this._dbusOwnerId);
            this._dbusOwnerId = 0;
        }

        console.log('[BeycoBridge] Disabled');
    }

    _watchWindow(win) {
        if (!win)
            return;

        if (!this._trackedWindows.has(win)) {
            const titleId = win.connect('notify::title', () => {
                if (isBeycoWindow(win)) {
                    if (this._managed.has(win))
                        this._placeWindow(win);
                    else
                        this._tryManageWindow(win);
                } else if (this._managed.has(win)) {
                    this._unmanageWindow(win);
                }
            });
            const unmanagedId = win.connect('unmanaged', () => {
                this._unmanageWindow(win);
                this._untrackWindow(win);
            });
            this._trackedWindows.set(win, [titleId, unmanagedId]);
        }

        if (isBeycoWindow(win))
            this._tryManageWindow(win);
    }

    _untrackWindow(win) {
        const ids = this._trackedWindows.get(win);
        if (!ids)
            return;
        for (const id of ids) {
            try {
                win.disconnect(id);
            } catch (_e) {
                // Ignore
            }
        }
        this._trackedWindows.delete(win);
    }

    _tryManageWindow(win) {
        if (this._managed.has(win)) {
            this._placeWindow(win);
            return;
        }

        const actor = win.get_compositor_private();
        if (!actor) {
            GLib.idle_add(GLib.PRIORITY_DEFAULT_IDLE, () => {
                if (this._trackedWindows.has(win) && isBeycoWindow(win) && !this._managed.has(win))
                    this._tryManageWindow(win);
                return GLib.SOURCE_REMOVE;
            });
            return;
        }

        actor.set_reactive(false);

        const raisedId = win.connect_after('raised', () => {
            this._stackBelowDesktopIcons(win, actor);
        });
        const minimizedId = win.connect('notify::minimized', () => {
            if (win.minimized)
                win.unminimize();
        });
        const destroyId = actor.connect('destroy', () => {
            this._unmanageWindow(win);
        });

        this._managed.set(win, {
            actor,
            raisedId,
            minimizedId,
            destroyId,
            settleTimerId: 0,
            targetRect: null,
        });

        this._placeWindow(win);
        console.log(`[BeycoBridge] Attached directly to ${win.get_title()}`);
    }

    _stackBelowDesktopIcons(win, actor) {
        try {
            win.stick();
            win.lower();
        } catch (_e) {
            // Ignore
        }

        const bgGroup = Main.layoutManager._backgroundGroup;
        if (!actor || !bgGroup)
            return;

        try {
            const actorParent = actor.get_parent();
            const bgParent = bgGroup.get_parent();
            if (actorParent && actorParent === bgParent) {
                // Directly above static desktop wallpaper, below DING desktop icons & all normal apps!
                actorParent.set_child_above_sibling(actor, bgGroup);
            }
        } catch (_e) {
            // Ignore
        }
    }

    _placeWindow(win) {
        const rec = this._managed.get(win);
        if (!rec)
            return;

        const rect = resolveTargetRect(win);
        if (!rect)
            return;
        rec.targetRect = rect;

        if (rec.settleTimerId) {
            GLib.source_remove(rec.settleTimerId);
            rec.settleTimerId = 0;
        }

        const applyMove = () => {
            try {
                // Move real Meta.Window directly to target monitor coordinates (no Clutter.Clone!)
                win.move_resize_frame(true, rect.x, rect.y, rect.width, rect.height);
            } catch (_e) {
                try {
                    win.move_frame(true, rect.x, rect.y);
                } catch (_e2) {
                    // Ignore
                }
            }
            this._stackBelowDesktopIcons(win, rec.actor);
        };

        applyMove();

        // Re-apply after Qt/Mutter finishes initial surface map and size commit
        rec.settleTimerId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, 220, () => {
            rec.settleTimerId = 0;
            if (this._managed.has(win))
                applyMove();
            return GLib.SOURCE_REMOVE;
        });

        console.log(`[BeycoBridge] Moved BeycoCanvas to (${rect.x},${rect.y} ${rect.width}x${rect.height})`);
    }

    _restackAll() {
        for (const [win, rec] of this._managed.entries()) {
            this._stackBelowDesktopIcons(win, rec.actor);
        }
    }

    _relayoutAll() {
        for (const win of this._managed.keys())
            this._placeWindow(win);
    }

    _unmanageWindow(win) {
        const rec = this._managed.get(win);
        if (!rec)
            return;

        this._managed.delete(win);

        if (rec.settleTimerId) {
            GLib.source_remove(rec.settleTimerId);
            rec.settleTimerId = 0;
        }

        for (const id of [rec.raisedId, rec.minimizedId]) {
            try {
                if (id)
                    win.disconnect(id);
            } catch (_e) {
                // Ignore
            }
        }

        try {
            if (rec.actor) {
                if (rec.destroyId)
                    rec.actor.disconnect(rec.destroyId);
                rec.actor.set_reactive(true);
            }
        } catch (_e) {
            // Ignore
        }
    }
}
