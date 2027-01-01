/**
 * @license
 * SPDX-License-Identifier: Apache-2.0
 */

import React, { useState, useEffect, useCallback } from 'react';
import { HardDrive, FolderOpen, Plus } from 'lucide-react';
import { HomeDashboard } from './components/HomeDashboard';
import { TopNavigation } from './components/TopNavigation';
import { SecondaryViews } from './components/SecondaryViews';
import { TiramisuWindow } from './components/TiramisuWindow';
import { useXboxGamepad } from './utils/useXboxGamepad';
import {
  NavTabId,
  GameItem,
  ModItem,
  DevModeSettings,
  INITIAL_GAMES,
  INITIAL_MODS,
  INITIAL_DEV_SETTINGS,
  calculateStorageMetrics,
  stepCardSelection,
} from './utils/dashboardLogic';

const NAV_ORDER: NavTabId[] = ['home', 'library', 'mods', 'tools', 'settings'];

export default function App() {
  const [activeTab, setActiveTab] = useState<NavTabId>('home');
  const [games, setGames] = useState<GameItem[]>(INITIAL_GAMES);
  const [mods, setMods] = useState<ModItem[]>(INITIAL_MODS);
  const [devSettings, setDevSettings] = useState<DevModeSettings>(INITIAL_DEV_SETTINGS);
  const [selectedCardIndex, setSelectedCardIndex] = useState<number>(1);
  const [searchQuery, setSearchQuery] = useState<string>('');

  // Real Windows State
  const [launchingGame, setLaunchingGame] = useState<GameItem | null>(null);
  const [chaptersWindowGameId, setChaptersWindowGameId] = useState<string | null>(null);
  const [configWindowGameId, setConfigWindowGameId] = useState<string | null>(null);
  const [showStorageWindow, setShowStorageWindow] = useState<boolean>(false);
  const [showNetworkWindow, setShowNetworkWindow] = useState<boolean>(false);
  const [showDevAccountWindow, setShowDevAccountWindow] = useState<boolean>(false);
  const [installModTargetGameId, setInstallModTargetGameId] = useState<string | null>(null);

  // Form states inside windows
  const [newSnapshotName, setNewSnapshotName] = useState<string>('');
  const [newModName, setNewModName] = useState<string>('');
  const [newModFileName, setNewModFileName] = useState<string>('');
  const [newModCategory, setNewModCategory] = useState<
    '帧率' | '图形' | '玩法' | '手柄'
  >('帧率');
  const [modFormError, setModFormError] = useState<string>('');

  // Continue Playing shows the first 5 featured titles matching the concept layout
  const continuePlayingGames = games.slice(0, 5);
  const activeGame = continuePlayingGames[selectedCardIndex] || continuePlayingGames[0];
  const storageMetrics = calculateStorageMetrics(games, 0.0, 1.0);

  const chaptersWindowGame = games.find((g) => g.id === chaptersWindowGameId) || null;
  const configWindowGame = games.find((g) => g.id === configWindowGameId) || null;

  const hasOpenWindow = Boolean(
    launchingGame ||
      chaptersWindowGame ||
      configWindowGame ||
      showStorageWindow ||
      showNetworkWindow ||
      showDevAccountWindow ||
      installModTargetGameId
  );

  const closeAllWindows = useCallback(() => {
    setLaunchingGame(null);
    setChaptersWindowGameId(null);
    setConfigWindowGameId(null);
    setShowStorageWindow(false);
    setShowNetworkWindow(false);
    setShowDevAccountWindow(false);
    setInstallModTargetGameId(null);
  }, []);

  // Real W3C Gamepad API Integration for Xbox Series X|S Controller Navigation
  const gamepadTelemetry = useXboxGamepad({
    onButtonPress: (btn) => {
      if (btn === 'B') {
        if (hasOpenWindow) {
          closeAllWindows();
        } else if (activeTab !== 'home') {
          setActiveTab('home');
        }
      } else if (btn === 'LB' && !hasOpenWindow) {
        const curIdx = NAV_ORDER.indexOf(activeTab);
        setActiveTab(NAV_ORDER[(curIdx - 1 + NAV_ORDER.length) % NAV_ORDER.length]);
      } else if (btn === 'RB' && !hasOpenWindow) {
        const curIdx = NAV_ORDER.indexOf(activeTab);
        setActiveTab(NAV_ORDER[(curIdx + 1) % NAV_ORDER.length]);
      } else if (btn === 'DPadRight' && activeTab === 'home' && !hasOpenWindow) {
        setSelectedCardIndex((prev) =>
          stepCardSelection(prev, continuePlayingGames.length, 1)
        );
      } else if (btn === 'DPadLeft' && activeTab === 'home' && !hasOpenWindow) {
        setSelectedCardIndex((prev) =>
          stepCardSelection(prev, continuePlayingGames.length, -1)
        );
      } else if (btn === 'A' && activeTab === 'home' && !hasOpenWindow) {
        setLaunchingGame(activeGame);
      } else if (btn === 'X' && activeTab === 'home' && !hasOpenWindow) {
        setChaptersWindowGameId(activeGame.id);
      } else if (btn === 'Y' && activeTab === 'home' && !hasOpenWindow) {
        setConfigWindowGameId(activeGame.id);
      }
    },
  });

  // Keyboard Navigation (ArrowLeft / ArrowRight / Enter / Escape)
  const handleKeyDown = useCallback(
    (e: KeyboardEvent) => {
      if (hasOpenWindow) {
        if (e.key === 'Escape') {
          closeAllWindows();
        }
        return;
      }

      if (
        e.defaultPrevented ||
        (e.target instanceof HTMLElement &&
          e.target.closest('button, a, input, textarea, select, [contenteditable=true]'))
      ) {
        return;
      }

      if (e.key === 'ArrowRight' && activeTab === 'home') {
        e.preventDefault();
        setSelectedCardIndex((prev) =>
          stepCardSelection(prev, continuePlayingGames.length, 1)
        );
      } else if (e.key === 'ArrowLeft' && activeTab === 'home') {
        e.preventDefault();
        setSelectedCardIndex((prev) =>
          stepCardSelection(prev, continuePlayingGames.length, -1)
        );
      } else if (e.key === 'Enter' && activeTab === 'home') {
        setLaunchingGame(activeGame);
      }
    },
    [hasOpenWindow, closeAllWindows, activeTab, continuePlayingGames.length, activeGame]
  );

  useEffect(() => {
    window.addEventListener('keydown', handleKeyDown);
    return () => window.removeEventListener('keydown', handleKeyDown);
  }, [handleKeyDown]);

  const handleUpdateDevSettings = (patch: Partial<DevModeSettings>) => {
    setDevSettings((prev) => ({ ...prev, ...patch }));
  };

  const handleUpdateGame = (gameId: string, patch: Partial<GameItem>) => {
    setGames((prev) =>
      prev.map((g) => (g.id === gameId ? { ...g, ...patch } : g))
    );
  };

  const handleToggleInstallGame = (gameId: string) => {
    setGames((prev) =>
      prev.map((g) => (g.id === gameId ? { ...g, installed: !g.installed } : g))
    );
  };

  const handleToggleFavoriteGame = (gameId: string) => {
    setGames((prev) =>
      prev.map((g) => (g.id === gameId ? { ...g, favorite: !g.favorite } : g))
    );
  };

  const handleToggleMod = (modId: string) => {
    setMods((prev) =>
      prev.map((m) => (m.id === modId ? { ...m, enabled: !m.enabled } : m))
    );
  };

  const handleMoveModOrder = (modId: string, direction: 'up' | 'down') => {
    setMods((prev) => {
      const target = prev.find((m) => m.id === modId);
      if (!target) return prev;
      const sameGameMods = prev
        .filter((m) => m.gameId === target.gameId)
        .sort((a, b) => a.loadOrder - b.loadOrder);
      const idx = sameGameMods.findIndex((m) => m.id === modId);
      const swapIdx = direction === 'up' ? idx - 1 : idx + 1;
      if (swapIdx < 0 || swapIdx >= sameGameMods.length) return prev;

      const neighbor = sameGameMods[swapIdx];
      return prev.map((m) => {
        if (m.id === target.id) return { ...m, loadOrder: neighbor.loadOrder };
        if (m.id === neighbor.id) return { ...m, loadOrder: target.loadOrder };
        return m;
      });
    });
  };

  const handleCreateSaveSnapshot = (gameId: string) => {
    const label = newSnapshotName.trim() || '手动快速恢复存档';
    setGames((prev) =>
      prev.map((g) =>
        g.id === gameId
          ? {
              ...g,
              chapters: [
                {
                  id: `snap-${Date.now()}`,
                  name: label,
                  timestamp: '刚刚 · 19:42',
                  slot: `存档位 0${g.chapters.length + 1} （快速恢复）`,
                  progress: 100,
                },
                ...g.chapters,
              ],
            }
          : g
      )
    );
    setNewSnapshotName('');
  };

  const handleAddModSubmit = (e: React.FormEvent) => {
    e.preventDefault();
    if (!installModTargetGameId) return;
    if (!newModName.trim() || !newModFileName.trim()) {
      setModFormError('请填写模组名称和有效的软件包文件名（.pak、.asi 或 .dll）。');
      return;
    }

    const targetGame = games.find((g) => g.id === installModTargetGameId) || games[0];
    const cleanFile = newModFileName.trim();
    const existingCount = mods.filter((m) => m.gameId === targetGame.id).length;

    const created: ModItem = {
      id: `mod-${Date.now()}`,
      gameId: targetGame.id,
      gameName: targetGame.title,
      name: newModName.trim(),
      fileName: cleanFile,
      installPath: `D:\\Tiramisu\\Mods\\${targetGame.id}\\${cleanFile}`,
      author: 'LocalDevKit',
      version: '1.0.0',
      category: newModCategory,
      enabled: true,
      loadOrder: existingCount + 1,
      sizeMb: 28,
    };

    setMods((prev) => [...prev, created]);
    setNewModName('');
    setNewModFileName('');
    setModFormError('');
    setInstallModTargetGameId(null);
  };

  return (
    <div data-state={launchingGame ? 'playing' : activeTab} data-motion={devSettings.motion} className="dashboard">
      <TopNavigation
        activeTab={activeTab}
        onSelectTab={setActiveTab}
        onOpenHome={() => setActiveTab('home')}
        onOpenNetworkModal={() => setShowNetworkWindow(true)}
        onOpenArchModal={() => setShowDevAccountWindow(true)}
      />

      <div className="workspace">
        <div className="workspace-context">
          <span>{devSettings.consoleModel}</span>
          <span title="使用浏览器中的示例数据">设计预览</span>
        </div>
        {activeTab !== 'home' ? (
          <main className="flex flex-col justify-start my-1">
            <SecondaryViews
              activeTab={activeTab}
              allGames={games}
              mods={mods}
              searchQuery={searchQuery}
              onSearchChange={setSearchQuery}
              onLaunchGame={(game) => setLaunchingGame(game)}
              onOpenGameChapters={(game) => setChaptersWindowGameId(game.id)}
              onOpenGameConfig={(game) => setConfigWindowGameId(game.id)}
              onToggleInstallGame={handleToggleInstallGame}
              onToggleFavoriteGame={handleToggleFavoriteGame}
              onToggleMod={handleToggleMod}
              onMoveModOrder={handleMoveModOrder}
              onOpenInstallModWindow={(gameId) => {
                setModFormError('');
                setInstallModTargetGameId(gameId);
              }}
              onOpenRegisterPackageWindow={() => setShowDevAccountWindow(true)}
              onOpenStorageWindow={() => setShowStorageWindow(true)}
              onOpenNetworkWindow={() => setShowNetworkWindow(true)}
              devSettings={devSettings}
              onUpdateDevSettings={handleUpdateDevSettings}
              gamepadTelemetry={gamepadTelemetry}
            />
          </main>
        ) : (
          <HomeDashboard
            game={activeGame}
            recent={continuePlayingGames}
            libraryCount={games.length}
            storage={storageMetrics}
            selected={selectedCardIndex}
            select={setSelectedCardIndex}
            play={setLaunchingGame}
            openChapters={() => setChaptersWindowGameId(activeGame.id)}
            openConfig={() => setConfigWindowGameId(activeGame.id)}
            openLibrary={() => setActiveTab('library')}
            openStorage={() => setShowStorageWindow(true)}
          />
        )}
        <footer className="workspace-foot">
          <span>示例游戏库</span>
          <span><kbd>←</kbd><kbd>→</kbd> 选择 <kbd>Enter</kbd> 开始</span>
        </footer>
      </div>

      {/* ============================================================================
       * WINDOW 1: Game Runner & UWP Swapchain Host Window
       * ========================================================================== */}
      {launchingGame && (
        <TiramisuWindow
          title={`${launchingGame.title} — 启动预览`}
          subtitle={`游戏 ID ${launchingGame.titleId} · ${launchingGame.storageDrive}`}
          systemPath={launchingGame.executablePath}
          onClose={() => setLaunchingGame(null)}
          maxWidthClass="max-w-3xl"
        >
          <div className="space-y-5">
            <div className="rounded-2xl overflow-hidden aspect-[16/9] relative border border-white/12 bg-[#100e14]">
              <img
                src={launchingGame.heroImage}
                alt={launchingGame.title}
                referrerPolicy="no-referrer"
                className="w-full h-full object-cover"
              />
              <div className="absolute inset-0 bg-gradient-to-t from-black/90 via-black/30 to-transparent flex flex-col justify-between p-5">
                <div className="flex items-center justify-between">
                  <span className="px-3 py-1 rounded-full bg-black/60 border border-white/15 font-mono text-xs text-[#cbbab5]">
                    {devSettings.consoleModel} · 启动示例
                  </span>
                  <span className="px-3 py-1 rounded-full bg-black/60 border border-white/15 font-mono text-xs text-white tabular-nums">
                    {launchingGame.fpsTarget} FPS · {launchingGame.resolution}
                  </span>
                </div>

                <div className="flex items-end justify-between gap-4">
                  <div>
                    <div className="text-xs font-mono text-[#b5aeb0]">
                      命令行 {launchingGame.executablePath} {launchingGame.launchArgs}
                    </div>
                    <div className="text-lg font-bold text-white mt-0.5">
                      启动配置预览
                    </div>
                  </div>
                </div>
              </div>
            </div>

            <div className="flex flex-wrap items-center justify-between gap-3">
              <div className="flex items-center gap-2.5">
                <button
                  type="button"
                  onClick={() => {
                    const targetId = launchingGame.id;
                    setLaunchingGame(null);
                    setChaptersWindowGameId(targetId);
                  }}
                  className="px-4 py-2 rounded-full bg-white/10 hover:bg-white/15 text-xs font-semibold text-white cursor-pointer"
                >
                  管理即时存档 ({launchingGame.chapters.length})
                </button>
                <button
                  type="button"
                  onClick={() => {
                    const targetId = launchingGame.id;
                    setLaunchingGame(null);
                    setConfigWindowGameId(targetId);
                  }}
                  className="px-4 py-2 rounded-full bg-white/10 hover:bg-white/15 text-xs font-semibold text-white cursor-pointer"
                >
                  启动参数与显示
                </button>
              </div>

              <button
                type="button"
                onClick={() => setLaunchingGame(null)}
                className="px-6 py-2.5 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
              >
                挂起并返回主页
              </button>
            </div>
          </div>
        </TiramisuWindow>
      )}

      {/* ============================================================================
       * WINDOW 2: Save States, Chapters & Quick Resume Manager Window
       * ========================================================================== */}
      {chaptersWindowGame && (
        <TiramisuWindow
          title={`${chaptersWindowGame.title} — 即时存档与快速恢复`}
          subtitle={`总游玩时长 ${chaptersWindowGame.playTimeHours} 小时 · NVMe 存档容器`}
          systemPath={`E:\\DevelopmentFiles\\Saves\\${chaptersWindowGame.titleId}\\`}
          onClose={() => setChaptersWindowGameId(null)}
          maxWidthClass="max-w-3xl"
        >
          <div className="space-y-5">
            {/* Create New Snapshot Bar */}
            <div className="p-4 rounded-2xl bg-white/[0.04] border border-white/10 flex flex-wrap items-center justify-between gap-3">
              <input
                type="text"
                value={newSnapshotName}
                onChange={(e) => setNewSnapshotName(e.target.value)}
                placeholder="快照名称（例如第二阶段检查点）…"
                aria-label="新建存档快照名称"
                className="flex-1 min-w-[220px] px-4 py-2 rounded-full bg-black/40 border border-white/15 text-xs text-white placeholder:text-[#867e81] focus:outline-none focus:border-[#cbbab5]"
              />
              <button
                type="button"
                onClick={() => handleCreateSaveSnapshot(chaptersWindowGame.id)}
                className="px-5 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer flex items-center gap-1.5"
              >
                <Plus className="w-3.5 h-3.5" />
                <span>创建快速恢复快照</span>
              </button>
            </div>

            {/* Save Slots Table */}
            <div className="divide-y divide-white/10">
              {chaptersWindowGame.chapters.map((ch) => (
                <div
                  key={ch.id}
                  className="py-3.5 flex items-center justify-between gap-4"
                >
                  <div>
                    <div className="flex items-center gap-2.5">
                      <span className="text-sm font-bold text-white">{ch.name}</span>
                      <span className="text-xs font-mono text-[#cbbab5]">
                        · {ch.slot}
                      </span>
                    </div>
                    <div className="text-xs text-[#9e9699] mt-0.5 tabular-nums">
                      保存时间 {ch.timestamp} · 章节完成度 {ch.progress}%
                    </div>
                  </div>

                  <button
                    type="button"
                    onClick={() => {
                      const target = chaptersWindowGame;
                      setChaptersWindowGameId(null);
                      setLaunchingGame(target);
                    }}
                    className="px-5 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer shrink-0"
                  >
                    读取存档
                  </button>
                </div>
              ))}
            </div>
          </div>
        </TiramisuWindow>
      )}

      {/* ============================================================================
       * WINDOW 3: Per-Game UWP Launch & Display Configuration Window
       * ========================================================================== */}
      {configWindowGame && (
        <TiramisuWindow
          title={`${configWindowGame.title} — 游戏启动配置`}
          subtitle={`程序包状态 ${configWindowGame.uwpPackageStatus} · 游戏 ID ${configWindowGame.titleId}`}
          systemPath={configWindowGame.executablePath}
          onClose={() => setConfigWindowGameId(null)}
          maxWidthClass="max-w-3xl"
        >
          <div className="divide-y divide-white/10 text-sm">
            {/* Executable & Launch Args */}
            <div className="pb-4 space-y-2">
              <label className="block text-xs font-semibold text-[#cbbab5]">
                程序启动命令行参数
              </label>
              <input
                type="text"
                value={configWindowGame.launchArgs}
                onChange={(e) =>
                  handleUpdateGame(configWindowGame.id, { launchArgs: e.target.value })
                }
                aria-label="程序命令行参数"
                className="w-full px-4 py-2.5 rounded-xl bg-black/45 border border-white/15 font-mono text-xs text-white focus:outline-none focus:border-[#cbbab5]"
              />
            </div>

            {/* Internal Resolution */}
            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="font-semibold text-white">DirectX 12 内部后备缓冲区分辨率</div>
                <div className="text-xs text-[#9e9699]">
                  覆盖 UWP CoreWindow 的缩放比例，适用于 {devSettings.consoleModel}
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['2160p 4K', '1440p QHD', '1080p FHD'] as const).map((res) => (
                  <button
                    key={res}
                    type="button"
                    onClick={() =>
                      handleUpdateGame(configWindowGame.id, { resolution: res })
                    }
                    className={`px-3.5 py-1.5 rounded-full text-xs font-bold cursor-pointer tabular-nums ${
                      configWindowGame.resolution === res
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {res}
                  </button>
                ))}
              </div>
            </div>

            {/* Frame Rate Target */}
            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="font-semibold text-white">目标帧率与可变刷新率</div>
                <div className="text-xs text-[#9e9699]">
                  显示器支持 HDMI 2.1 可变刷新率时可启用 120 Hz
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {([120, 60] as const).map((fps) => (
                  <button
                    key={fps}
                    type="button"
                    onClick={() =>
                      handleUpdateGame(configWindowGame.id, { fpsTarget: fps })
                    }
                    className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer tabular-nums ${
                      configWindowGame.fpsTarget === fps
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {fps} FPS
                  </button>
                ))}
              </div>
            </div>

            {/* Drive Location */}
            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="font-semibold text-white">已挂载的存储卷</div>
                <div className="text-xs text-[#9e9699]">
                  在开发者模式内置 NVMe 和 USB 3.2 存储设备之间移动游戏包
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['内置 NVMe (E:\\)', '外接 USB 3.2 (D:\\)'] as const).map(
                  (drive) => (
                    <button
                      key={drive}
                      type="button"
                      onClick={() =>
                        handleUpdateGame(configWindowGame.id, { storageDrive: drive })
                      }
                      className={`px-3.5 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                        configWindowGame.storageDrive === drive
                          ? 'tiramisu-pill-accent'
                          : 'text-[#d5cecc] hover:text-white'
                      }`}
                    >
                      {drive}
                    </button>
                  )
                )}
              </div>
            </div>

            <div className="pt-4 flex items-center justify-end gap-3">
              <button
                type="button"
                onClick={() => {
                  const target = configWindowGame;
                  setConfigWindowGameId(null);
                  setLaunchingGame(target);
                }}
                className="px-6 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
              >
                保存并启动游戏
              </button>
            </div>
          </div>
        </TiramisuWindow>
      )}

      {/* ============================================================================
       * WINDOW 4: Storage & Partition Manager Window
       * ========================================================================== */}
      {showStorageWindow && (
        <TiramisuWindow
          title="Xbox 开发者模式存储和分区管理"
          subtitle={`${storageMetrics.usedGb} GB 已用 · ${storageMetrics.freeGb} GB 可用，共 ${storageMetrics.totalTb} TB`}
          systemPath="E:\DevelopmentFiles & D:\Tiramisu"
          onClose={() => setShowStorageWindow(false)}
          maxWidthClass="max-w-4xl"
        >
          <div className="space-y-5">
            {/* Volume Summary Strip */}
            <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
              <div className="p-4 rounded-2xl bg-white/[0.04] border border-white/10">
                <div className="flex items-center justify-between text-xs font-semibold text-[#cbbab5]">
                  <span>内部开发者存储 (E:\DevelopmentFiles)</span>
                  <HardDrive className="w-4 h-4" />
                </div>
                <div className="text-lg font-bold text-white mt-1 tabular-nums">
                  {games
                    .filter(
                      (g) => g.installed && g.storageDrive === '内置 NVMe (E:\\)'
                    )
                    .reduce((acc, g) => acc + g.sizeGb, 0)
                    .toFixed(1)}{' '}
                  GB 已分配
                </div>
                <p className="text-xs text-[#9e9699] mt-0.5">
                  PCIe 4.0 Xbox 快速架构 · DirectStorage 1.2 队列
                </p>
              </div>

              <div className="p-4 rounded-2xl bg-white/[0.04] border border-white/10">
                <div className="flex items-center justify-between text-xs font-semibold text-[#cbbab5]">
                  <span>外接 USB 3.2 NTFS 存储 (D:\Tiramisu\Games)</span>
                  <FolderOpen className="w-4 h-4" />
                </div>
                <div className="text-lg font-bold text-white mt-1 tabular-nums">
                  {games
                    .filter(
                      (g) => g.installed && g.storageDrive === '外接 USB 3.2 (D:\\)'
                    )
                    .reduce((acc, g) => acc + g.sizeGb, 0)
                    .toFixed(1)}{' '}
                  GB 已分配
                </div>
                <p className="text-xs text-[#9e9699] mt-0.5">
                  已启用广泛文件系统访问 · 支持热插拔
                </p>
              </div>
            </div>

            {/* Game Packages Table */}
            <div className="divide-y divide-white/10">
              {games.map((g) => (
                <div
                  key={g.id}
                  className="py-3 flex flex-wrap items-center justify-between gap-4"
                >
                  <div className="flex items-center gap-3 min-w-0">
                    <img
                      src={g.cardImage}
                      alt={g.title}
                      referrerPolicy="no-referrer"
                      className="w-14 h-9 rounded-lg object-cover shrink-0 border border-white/10"
                    />
                    <div className="min-w-0">
                      <div className="text-sm font-bold text-white truncate">
                        {g.title}
                      </div>
                      <div className="text-xs font-mono text-[#9e9699] truncate tabular-nums">
                        {g.storageDrive} · {g.sizeGb} GB · 游戏 ID {g.titleId}
                      </div>
                    </div>
                  </div>

                  <div className="flex items-center gap-2 shrink-0">
                    <button
                      type="button"
                      onClick={() =>
                        handleUpdateGame(g.id, {
                          storageDrive:
                            g.storageDrive === '内置 NVMe (E:\\)'
                              ? '外接 USB 3.2 (D:\\)'
                              : '内置 NVMe (E:\\)',
                        })
                      }
                      className="px-3.5 py-1.5 rounded-full bg-white/[0.06] hover:bg-white/12 text-xs font-medium text-[#d5cecc] cursor-pointer"
                    >
                      移至 {g.storageDrive === '内置 NVMe (E:\\)' ? 'D:\\' : 'E:\\'}
                    </button>
                    <button
                      type="button"
                      onClick={() => handleToggleInstallGame(g.id)}
                      className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer min-w-[96px] ${
                        g.installed
                          ? 'tiramisu-pill-accent'
                          : 'bg-white/10 text-[#b5aeb0] hover:text-white'
                      }`}
                    >
                      {g.installed ? '已挂载' : '挂载程序包'}
                    </button>
                  </div>
                </div>
              ))}
            </div>
          </div>
        </TiramisuWindow>
      )}

      {/* ============================================================================
       * WINDOW 5: Xbox Device Portal & Network SMB Share Window
       * ========================================================================== */}
      {showNetworkWindow && (
        <TiramisuWindow
          title="Xbox 设备门户与远程文件共享"
          subtitle="管理 Xbox Series X∕S 开发者模式的局域网部署地址"
          systemPath="https://192.168.1.84:11443"
          onClose={() => setShowNetworkWindow(false)}
          maxWidthClass="max-w-2xl"
        >
          <div className="divide-y divide-white/10 text-sm">
            <div className="py-3.5 flex items-center justify-between">
              <div>
                <div className="font-semibold text-white">Xbox 无线网络接口</div>
                <div className="text-xs font-mono text-[#9e9699]">
                  IPv4 192.168.1.84 · 网关 192.168.1.1 · Wi-Fi 6E (5 GHz)
                </div>
              </div>
              <span className="font-mono text-xs text-[#cbbab5]">已连接</span>
            </div>

            <div className="py-3.5 flex items-center justify-between">
              <div>
                <div className="font-semibold text-white">Windows 设备门户（HTTPS 端口 11443）</div>
                <div className="text-xs text-[#9e9699]">
                  远程安装 AppX 并查看 Xbox 实时性能图表
                </div>
              </div>
              <button
                type="button"
                onClick={() =>
                  handleUpdateDevSettings({
                    devPortalHttps: !devSettings.devPortalHttps,
                  })
                }
                className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                  devSettings.devPortalHttps
                    ? 'tiramisu-pill-accent'
                    : 'bg-white/10 text-white'
                }`}
              >
                {devSettings.devPortalHttps ? '已启用' : '已禁用'}
              </button>
            </div>

            <div className="py-3.5 flex items-center justify-between">
              <div>
                <div className="font-semibold text-white">
                  SMB 网络共享（DevelopmentFiles）
                </div>
                <div className="text-xs text-[#9e9699]">
                  在局域网中通过 Windows 文件资源管理器直接读写
                </div>
              </div>
              <button
                type="button"
                onClick={() =>
                  handleUpdateDevSettings({
                    smbShareEnabled: !devSettings.smbShareEnabled,
                  })
                }
                className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                  devSettings.smbShareEnabled
                    ? 'tiramisu-pill-accent'
                    : 'bg-white/10 text-white'
                }`}
              >
                {devSettings.smbShareEnabled ? '已挂载' : '未挂载'}
              </button>
            </div>

            <div className="py-3.5 flex items-center justify-between">
              <div>
                <div className="font-semibold text-white">
                  FTP 服务器 (ftp://192.168.1.84:2121)
                </div>
                <div className="text-xs text-[#9e9699]">
                  高速批量传输游戏与模组
                </div>
              </div>
              <button
                type="button"
                onClick={() =>
                  handleUpdateDevSettings({
                    ftpServerEnabled: !devSettings.ftpServerEnabled,
                  })
                }
                className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                  devSettings.ftpServerEnabled
                    ? 'tiramisu-pill-accent'
                    : 'bg-white/10 text-white'
                }`}
              >
                {devSettings.ftpServerEnabled ? '运行中' : '已停止'}
              </button>
            </div>
          </div>
        </TiramisuWindow>
      )}

      {/* ============================================================================
       * WINDOW 6: Xbox Dev Mode Account, Hardware Profile & UWP Shell Bridge Window
       * ========================================================================== */}
      {showDevAccountWindow && (
        <TiramisuWindow
          title="Tiramisu 开发者模式沙盒与程序包管理"
          subtitle={`当前沙盒 ${devSettings.sandboxId} · 硬件 ${devSettings.consoleModel}`}
          systemPath="ms-appx:///Tiramisu.UWP/"
          onClose={() => setShowDevAccountWindow(false)}
          maxWidthClass="max-w-3xl"
        >
          <div className="space-y-5 text-sm">
            <div className="p-4 rounded-2xl bg-white/[0.04] border border-white/10 flex flex-wrap items-center justify-between gap-4">
              <div className="flex items-center gap-3.5">
                <img
                  src="/assets/tiramisu/avatar_bear.png"
                  alt="Tiramisu 开发者资料"
                  referrerPolicy="no-referrer"
                  className="w-12 h-12 rounded-full border border-white/20"
                />
                <div>
                  <div className="font-bold text-white text-base">
                    Tiramisu 开发套件用户
                  </div>
                  <div className="text-xs font-mono text-[#cbbab5]">
                    合作伙伴中心开发者模式已激活 · 游戏专用资源（示例值 13.5 GB）
                  </div>
                </div>
              </div>

              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['Xbox Series X', 'Xbox Series S'] as const).map((model) => (
                  <button
                    key={model}
                    type="button"
                    onClick={() => handleUpdateDevSettings({ consoleModel: model })}
                    className={`px-3.5 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                      devSettings.consoleModel === model
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {model}
                  </button>
                ))}
              </div>
            </div>

            <div className="p-4 rounded-2xl bg-[#100e14] border border-white/10 space-y-2">
              <div className="text-xs font-bold text-[#cbbab5] uppercase tracking-wider">
                Xbox Series X∕S UWP 界面设计预览
              </div>
              <p className="text-xs text-[#b5aeb0] leading-relaxed">
                此页面展示了设想中的 Xbox UWP <strong>WebView2</strong> 界面，使用浏览器中的示例游戏和设置。实际 Xbox 客户端使用原生 C++ 和 DirectX 渲染。此预览不会在主机上启动游戏、安装模组或修改系统设置。
              </p>
            </div>
          </div>
        </TiramisuWindow>
      )}

      {/* ============================================================================
       * WINDOW 7: Install New Mod Package (.pak / .asi / .dll) Window
       * ========================================================================== */}
      {installModTargetGameId && (
        <TiramisuWindow
          title="挂载虚拟文件系统模组包"
          subtitle={`目标游戏 ${
            games.find((g) => g.id === installModTargetGameId)?.title || ''
          }`}
          systemPath={`D:\\Tiramisu\\Mods\\${installModTargetGameId}\\`}
          onClose={() => setInstallModTargetGameId(null)}
          maxWidthClass="max-w-xl"
        >
          <form onSubmit={handleAddModSubmit} className="space-y-4 text-sm">
            {modFormError && (
              <div className="p-3 rounded-xl bg-[#b92b27]/20 border border-[#b92b27] text-xs text-white">
                {modFormError}
              </div>
            )}

            <div>
              <label className="block text-xs font-semibold text-[#cbbab5] mb-1.5">
                模组显示名称
              </label>
              <input
                type="text"
                value={newModName}
                onChange={(e) => setNewModName(e.target.value)}
                placeholder="例如 120 Hz 可变刷新率动态分辨率解锁"
                className="w-full px-4 py-2.5 rounded-xl bg-black/45 border border-white/15 text-xs text-white focus:outline-none focus:border-[#cbbab5]"
              />
            </div>

            <div>
              <label className="block text-xs font-semibold text-[#cbbab5] mb-1.5">
                模组目录中的程序包文件名{installModTargetGameId}\
              </label>
              <input
                type="text"
                value={newModFileName}
                onChange={(e) => setNewModFileName(e.target.value)}
                placeholder="例如 vrr_unlock_120hz.asi"
                className="w-full px-4 py-2.5 rounded-xl bg-black/45 border border-white/15 font-mono text-xs text-white focus:outline-none focus:border-[#cbbab5]"
              />
            </div>

            <div>
              <span className="block text-xs font-semibold text-[#cbbab5] mb-1.5">
                模组类别
              </span>
              <div className="flex flex-wrap gap-2">
                {(['帧率', '图形', '玩法', '手柄'] as const).map(
                  (cat) => (
                    <button
                      key={cat}
                      type="button"
                      onClick={() => setNewModCategory(cat)}
                      className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                        newModCategory === cat
                          ? 'tiramisu-pill-accent'
                          : 'bg-white/10 text-white'
                      }`}
                    >
                      {cat}
                    </button>
                  )
                )}
              </div>
            </div>

            <div className="pt-3 flex items-center justify-end gap-2">
              <button
                type="button"
                onClick={() => setInstallModTargetGameId(null)}
                className="px-4 py-2 rounded-full bg-white/10 text-xs font-semibold text-white cursor-pointer"
              >
                取消
              </button>
              <button
                type="submit"
                className="px-6 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
              >
                挂载模组并加入加载列表
              </button>
            </div>
          </form>
        </TiramisuWindow>
      )}
    </div>
  );
}
