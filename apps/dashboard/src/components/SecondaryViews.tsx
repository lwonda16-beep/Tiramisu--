import React, { useState } from 'react';
import {
  Play,
  Search,
  HardDrive,
  FolderOpen,
  Sliders,
  Plus,
  ArrowUp,
  ArrowDown,
  Gamepad2,
  RefreshCw,
  Wifi,
  Star,
  Check,
  Trash2,
  Download,
} from 'lucide-react';
import {
  GameItem,
  ModItem,
  DevModeSettings,
  filterGamesByQuery,
} from '../utils/dashboardLogic';
import { GamepadTelemetry } from '../utils/useXboxGamepad';

interface SecondaryViewsProps {
  activeTab: 'library' | 'mods' | 'tools' | 'settings';
  allGames: GameItem[];
  mods: ModItem[];
  searchQuery: string;
  onSearchChange: (q: string) => void;
  onLaunchGame: (game: GameItem) => void;
  onOpenGameChapters: (game: GameItem) => void;
  onOpenGameConfig: (game: GameItem) => void;
  onToggleInstallGame: (gameId: string) => void;
  onToggleFavoriteGame: (gameId: string) => void;
  onToggleMod: (modId: string) => void;
  onMoveModOrder: (modId: string, direction: 'up' | 'down') => void;
  onOpenInstallModWindow: (gameId: string) => void;
  onOpenRegisterPackageWindow: () => void;
  onOpenStorageWindow: () => void;
  onOpenNetworkWindow: () => void;
  devSettings: DevModeSettings;
  onUpdateDevSettings: (patch: Partial<DevModeSettings>) => void;
  gamepadTelemetry: GamepadTelemetry;
}

export const SecondaryViews: React.FC<SecondaryViewsProps> = ({
  activeTab,
  allGames,
  mods,
  searchQuery,
  onSearchChange,
  onLaunchGame,
  onOpenGameChapters,
  onOpenGameConfig,
  onToggleInstallGame,
  onToggleFavoriteGame,
  onToggleMod,
  onMoveModOrder,
  onOpenInstallModWindow,
  onOpenRegisterPackageWindow,
  onOpenStorageWindow,
  onOpenNetworkWindow,
  devSettings,
  onUpdateDevSettings,
  gamepadTelemetry,
}) => {
  // Library state
  const [libraryFilter, setLibraryFilter] = useState<
    'all' | 'installed' | 'internal' | 'usb' | 'favorites'
  >('all');
  const [inspectedGameId, setInspectedGameId] = useState<string>(allGames[0]?.id || 'gow3');

  // Mods state
  const [selectedModGameId, setSelectedModGameId] = useState<string>('gow3');

  // Tools state
  const [activeToolPane, setActiveToolPane] = useState<
    'devportal' | 'scanner' | 'controller' | 'shadercache'
  >('devportal');
  const [scanLog, setScanLog] = useState<string[]>([
    '[UWP.IO] 已挂载 D:\\Tiramisu\\Games (NTFS USB 3.2 Gen 1)',
    '[UWP.IO] 已挂载 E:\\DevelopmentFiles\\WindowsApps（内置 NVMe）',
    '[AppX] 已验证 12 个游戏清单，无损坏',
  ]);
  const [simulatedButton, setSimulatedButton] = useState<string | null>(null);

  // Settings state
  const [settingsCategory, setSettingsCategory] = useState<
    'sandbox' | 'display' | 'controller' | 'shell'
  >('sandbox');

  const filteredLibraryGames = filterGamesByQuery(allGames, searchQuery, libraryFilter);
  const inspectedGame =
    allGames.find((g) => g.id === inspectedGameId) ||
    filteredLibraryGames[0] ||
    allGames[0];

  /* ============================================================================
   * 1. LIBRARY MENU — 2-Pane Xbox Dev Mode Game Browser + Top Inspector Window
   * ========================================================================== */
  if (activeTab === 'library') {
    const counts = {
      all: allGames.length,
      installed: allGames.filter((g) => g.installed).length,
      internal: allGames.filter((g) => g.storageDrive === '内置 NVMe (E:\\)').length,
      usb: allGames.filter((g) => g.storageDrive === '外接 USB 3.2 (D:\\)').length,
      favorites: allGames.filter((g) => g.favorite).length,
    };

    return (
      <div className="grid grid-cols-1 lg:grid-cols-12 gap-4 items-stretch min-h-[540px]">
        {/* Left Rail: Drive & Partition Filter */}
        <aside className="lg:col-span-3 tiramisu-glass rounded-lg p-5 border border-white/10 flex flex-col justify-between gap-4">
          <div className="space-y-4">
            <div className="px-1">
              <h1 className="text-[18px] font-bold tracking-tight text-white">
                游戏库
              </h1>
              <p className="text-xs text-[#9e9699] mt-0.5 tabular-nums">
                {counts.installed} 款已安装 · {counts.all} 个程序包
              </p>
            </div>

            {/* Search Input */}
            <label className="relative flex items-center">
              <Search className="w-4 h-4 text-[#9e9699] absolute left-3.5 pointer-events-none" />
              <input
                type="search"
                value={searchQuery}
                onChange={(e) => onSearchChange(e.target.value)}
                placeholder="搜索名称或游戏 ID…"
                aria-label="筛选游戏库"
                className="w-full pl-9 pr-3 py-2 rounded-full bg-white/[0.05] border border-white/10 text-xs text-white placeholder:text-[#867e81] focus:outline-none focus:border-[#cbbab5]"
              />
            </label>

            {/* Filter Navigation Buttons */}
            <nav aria-label="按存储位置筛选" className="space-y-1">
              {[
                { id: 'all', label: '全部游戏', count: counts.all },
                { id: 'installed', label: '已安装可运行', count: counts.installed },
                { id: 'internal', label: '内置 NVMe (E:\\)', count: counts.internal },
                { id: 'usb', label: 'USB 3.2 设备 (D:\\)', count: counts.usb },
                { id: 'favorites', label: '置顶收藏', count: counts.favorites },
              ].map((item) => {
                const active = libraryFilter === item.id;
                return (
                  <button
                    key={item.id}
                    type="button"
                    onClick={() =>
                      setLibraryFilter(
                        item.id as 'all' | 'installed' | 'internal' | 'usb' | 'favorites'
                      )
                    }
                    className={`w-full flex items-center justify-between px-4 py-2.5 rounded-full text-xs font-semibold transition-colors cursor-pointer ${
                      active
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:bg-white/[0.06] hover:text-white'
                    }`}
                  >
                    <span>{item.label}</span>
                    <span
                      className={`tabular-nums font-mono ${
                        active ? 'text-[#171316]/80 font-bold' : 'text-[#8e8689]'
                      }`}
                    >
                      {item.count}
                    </span>
                  </button>
                );
              })}
            </nav>
          </div>

          <div className="pt-3 border-t border-white/10 space-y-2">
            <button
              type="button"
              onClick={onOpenRegisterPackageWindow}
              className="w-full flex items-center justify-center gap-2 py-2.5 px-4 rounded-full bg-white/[0.07] hover:bg-white/12 border border-white/10 text-xs font-semibold text-white transition-colors cursor-pointer"
            >
              <Plus className="w-3.5 h-3.5 text-[#cbbab5]" />
              <span>注册 AppX 或游戏路径</span>
            </button>
            <button
              type="button"
              onClick={onOpenStorageWindow}
              className="w-full flex items-center justify-center gap-2 py-2 px-4 rounded-full bg-transparent hover:bg-white/[0.05] text-xs font-medium text-[#b5aeb0] hover:text-white transition-colors cursor-pointer"
            >
              <HardDrive className="w-3.5 h-3.5" />
              <span>管理存储（412.6 GB / 1.0 TB）</span>
            </button>
          </div>
        </aside>

        {/* Right Workspace: Selected Game Detail Banner + Real Game Cover Grid */}
        <section className="lg:col-span-9 flex flex-col gap-4">
          {/* Top Inspector Strip for Selected Game */}
          {inspectedGame && (
            <div className="relative rounded-lg overflow-hidden border border-white/12 bg-[#141218] min-h-[188px] p-6 flex flex-col justify-between shadow-xl">
              <img
                src={inspectedGame.heroImage}
                alt={inspectedGame.title}
                referrerPolicy="no-referrer"
                className="absolute right-0 top-0 h-full w-[62%] object-cover object-center opacity-80 pointer-events-none"
              />
              <div
                className="absolute inset-0 pointer-events-none"
                style={{
                  background:
                    'linear-gradient(90deg, #141218 0%, #141218 38%, rgba(20,18,24,0.82) 58%, rgba(20,18,24,0.2) 100%)',
                }}
              />

              <div className="relative z-10 flex items-start justify-between gap-4">
                <div>
                  <div className="flex items-center gap-2 text-xs text-[#cbbab5] font-mono tabular-nums">
                    <span>游戏 ID {inspectedGame.titleId}</span>
                    <span aria-hidden="true">·</span>
                    <span>{inspectedGame.storageDrive}</span>
                    <span aria-hidden="true">·</span>
                    <span>{inspectedGame.uwpPackageStatus}</span>
                  </div>
                  <h2 className="text-2xl font-bold text-white tracking-tight mt-1">
                    {inspectedGame.title}
                  </h2>
                  <p className="text-xs font-mono text-[#a8a0a3] mt-0.5 truncate max-w-lg">
                    {inspectedGame.executablePath}
                  </p>
                </div>

                <button
                  type="button"
                  onClick={() => onToggleFavoriteGame(inspectedGame.id)}
                  aria-label={`切换收藏状态 ${inspectedGame.title}`}
                  className={`p-2.5 rounded-full border transition-colors cursor-pointer ${
                    inspectedGame.favorite
                      ? 'bg-[#cbbab5]/20 border-[#cbbab5] text-[#cbbab5]'
                      : 'bg-white/5 border-white/10 text-white/60 hover:text-white'
                  }`}
                >
                  <Star
                    className={`w-4 h-4 ${inspectedGame.favorite ? 'fill-[#cbbab5]' : ''}`}
                  />
                </button>
              </div>

              <div className="relative z-10 flex flex-wrap items-center justify-between gap-4 pt-4">
                <div className="flex items-center gap-2.5">
                  {inspectedGame.installed ? (
                    <button
                      type="button"
                      onClick={() => onLaunchGame(inspectedGame)}
                      className="tiramisu-pill-accent flex items-center gap-2.5 px-7 py-2.5 rounded-full text-sm font-bold text-[#171316] hover:brightness-105 cursor-pointer"
                    >
                      <Play className="w-4 h-4 fill-[#171316]" />
                      <span>开始</span>
                    </button>
                  ) : (
                    <button
                      type="button"
                      onClick={() => onToggleInstallGame(inspectedGame.id)}
                      className="tiramisu-pill-accent flex items-center gap-2 px-6 py-2.5 rounded-full text-sm font-bold text-[#171316] hover:brightness-105 cursor-pointer"
                    >
                      <Download className="w-4 h-4" />
                      <span>挂载并安装 ({inspectedGame.sizeGb} GB)</span>
                    </button>
                  )}

                  <button
                    type="button"
                    onClick={() => onOpenGameChapters(inspectedGame)}
                    className="px-4 py-2.5 rounded-full bg-[#25232a]/90 hover:bg-[#312e38] border border-white/12 text-xs font-semibold text-white cursor-pointer"
                  >
                    即时存档 ({inspectedGame.chapters.length})
                  </button>

                  <button
                    type="button"
                    onClick={() => onOpenGameConfig(inspectedGame)}
                    className="px-4 py-2.5 rounded-full bg-[#25232a]/90 hover:bg-[#312e38] border border-white/12 text-xs font-semibold text-white cursor-pointer"
                  >
                    启动配置
                  </button>

                  {inspectedGame.installed && (
                    <button
                      type="button"
                      onClick={() => onToggleInstallGame(inspectedGame.id)}
                      className="px-3.5 py-2.5 rounded-full bg-white/[0.06] hover:bg-white/12 text-xs font-medium text-[#b5aeb0] hover:text-white cursor-pointer"
                    >
                      卸载存储卷
                    </button>
                  )}
                </div>

                <div className="flex items-center gap-3 text-xs text-[#d0c9cb] tabular-nums">
                  <span>{inspectedGame.sizeGb} GB</span>
                  <span aria-hidden="true">·</span>
                  <span>{inspectedGame.resolution}</span>
                  <span aria-hidden="true">·</span>
                  <span>{inspectedGame.fpsTarget} Hz VRR</span>
                  <span aria-hidden="true">·</span>
                  <span>{inspectedGame.playTimeHours}小时游玩时长</span>
                </div>
              </div>
            </div>
          )}

          {/* Game Cover Art Grid (Real cover art for all 12 games) */}
          <div className="tiramisu-glass rounded-lg p-5 border border-white/10 flex-1">
            {filteredLibraryGames.length === 0 ? (
              <div className="py-12 text-center">
                <p className="text-sm text-[#b5aeb0]">
                  没有游戏符合筛选条件 “{searchQuery}".
                </p>
                <button
                  type="button"
                  onClick={() => {
                    onSearchChange('');
                    setLibraryFilter('all');
                  }}
                  className="mt-3 px-4 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
                >
                  显示全部游戏
                </button>
              </div>
            ) : (
              <div className="grid grid-cols-2 sm:grid-cols-3 xl:grid-cols-4 gap-3.5">
                {filteredLibraryGames.map((game) => {
                  const isFocused = inspectedGame?.id === game.id;
                  return (
                    <button
                      key={game.id}
                      type="button"
                      onClick={() => {
                        if (isFocused && game.installed) {
                          onLaunchGame(game);
                        } else {
                          setInspectedGameId(game.id);
                        }
                      }}
                      className={`group relative rounded-lg overflow-hidden bg-[#16141b] text-left transition-all duration-200 cursor-pointer focus:outline-none ${
                        isFocused
                          ? 'ring-2 ring-white shadow-[0_0_22px_rgba(255,255,255,0.22)]'
                          : 'ring-1 ring-white/10 hover:ring-white/35'
                      }`}
                    >
                      <div className="relative aspect-[16/9] w-full overflow-hidden bg-[#121016]">
                        <img
                          src={game.cardImage}
                          alt={game.title}
                          referrerPolicy="no-referrer"
                          className={`w-full h-full object-cover transition-transform duration-300 group-hover:scale-105 ${
                            game.installed ? 'opacity-100' : 'opacity-55'
                          }`}
                        />
                        <div className="absolute inset-0 bg-gradient-to-t from-black/85 via-black/15 to-transparent" />
                        <div className="absolute bottom-2.5 left-3 right-3 flex items-end justify-between gap-2">
                          <div className="min-w-0">
                            <div className="text-xs font-bold text-white truncate">
                              {game.title}
                            </div>
                            <div className="text-[11px] text-[#c2babc] tabular-nums mt-0.5">
                              {game.installed ? `${game.sizeGb} GB · 就绪` : `${game.sizeGb} GB · 未挂载`}
                            </div>
                          </div>
                        </div>
                      </div>
                    </button>
                  );
                })}
              </div>
            )}
          </div>
        </section>
      </div>
    );
  }

  /* ============================================================================
   * 2. MODS MENU — 2-Pane Xbox Dev Mode Virtual Filesystem Mod Load Order Manager
   * ========================================================================== */
  if (activeTab === 'mods') {
    const gamesWithMods = allGames.slice(0, 7);
    const activeModGame =
      allGames.find((g) => g.id === selectedModGameId) || allGames[0];
    const gameMods = mods
      .filter((m) => m.gameId === activeModGame.id)
      .sort((a, b) => a.loadOrder - b.loadOrder);

    return (
      <div className="grid grid-cols-1 lg:grid-cols-12 gap-4 items-stretch min-h-[540px]">
        {/* Left Game Target Selector */}
        <aside className="lg:col-span-4 tiramisu-glass rounded-lg p-5 border border-white/10 flex flex-col justify-between gap-4">
          <div>
            <div className="px-1 mb-3">
              <h1 className="text-[18px] font-bold tracking-tight text-white">
                虚拟文件系统模组加载器
              </h1>
              <p className="text-xs text-[#9e9699] mt-0.5">
                选择已安装的游戏，管理模组加载顺序
              </p>
            </div>

            <div className="space-y-1.5">
              {gamesWithMods.map((game) => {
                const isSelected = game.id === activeModGame.id;
                const count = mods.filter((m) => m.gameId === game.id && m.enabled).length;
                return (
                  <button
                    key={game.id}
                    type="button"
                    onClick={() => setSelectedModGameId(game.id)}
                    className={`w-full flex items-center gap-3 p-2 rounded-2xl transition-colors text-left cursor-pointer ${
                      isSelected
                        ? 'bg-[#cbbab5] text-[#171316]'
                        : 'hover:bg-white/[0.06] text-white'
                    }`}
                  >
                    <img
                      src={game.cardImage}
                      alt={game.title}
                      referrerPolicy="no-referrer"
                      className="w-14 h-9 rounded-lg object-cover shrink-0 border border-black/20"
                    />
                    <div className="min-w-0 flex-1">
                      <div className="text-xs font-bold truncate">{game.title}</div>
                      <div
                        className={`text-[11px] font-mono tabular-nums ${
                          isSelected ? 'text-[#171316]/75' : 'text-[#9e9699]'
                        }`}
                      >
                        游戏 ID {game.titleId} · {count} 运行中
                      </div>
                    </div>
                  </button>
                );
              })}
            </div>
          </div>

          <div className="pt-3 border-t border-white/10">
            <button
              type="button"
              onClick={() => onOpenInstallModWindow(activeModGame.id)}
              className="w-full flex items-center justify-center gap-2 py-2.5 px-4 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
            >
              <Plus className="w-4 h-4" />
              <span>安装模组包（.pak / .asi）</span>
            </button>
          </div>
        </aside>

        {/* Right Load Order Table */}
        <section className="lg:col-span-8 tiramisu-glass rounded-lg p-6 border border-white/10 flex flex-col justify-between gap-4">
          <div>
            <div className="flex flex-wrap items-center justify-between gap-4 pb-4 border-b border-white/10">
              <div className="flex items-center gap-3.5">
                <img
                  src={activeModGame.cardImage}
                  alt={activeModGame.title}
                  referrerPolicy="no-referrer"
                  className="w-20 h-12 rounded-xl object-cover border border-white/15"
                />
                <div>
                  <h2 className="text-lg font-bold text-white">{activeModGame.title}</h2>
                  <p className="text-xs font-mono text-[#a8a0a3] mt-0.5">
                    目标 {activeModGame.executablePath}
                  </p>
                </div>
              </div>

              <div className="flex items-center gap-2">
                <button
                  type="button"
                  onClick={() => onOpenInstallModWindow(activeModGame.id)}
                  className="px-4 py-2 rounded-full bg-white/[0.08] hover:bg-white/14 border border-white/10 text-xs font-semibold text-white cursor-pointer"
                >
                  添加模组文件
                </button>
                <button
                  type="button"
                  onClick={() => onLaunchGame(activeModGame)}
                  className="px-5 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer flex items-center gap-1.5"
                >
                  <Play className="w-3.5 h-3.5 fill-current" />
                  <span>带模组启动</span>
                </button>
              </div>
            </div>

            {/* Mod Load Order Rows */}
            {gameMods.length === 0 ? (
              <div className="py-16 text-center">
                <p className="text-sm text-[#b5aeb0]">
                  当前目录中没有已注册的模组{activeModGame.id}\
                </p>
                <button
                  type="button"
                  onClick={() => onOpenInstallModWindow(activeModGame.id)}
                  className="mt-3 px-4 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
                >
                  挂载首个模组包
                </button>
              </div>
            ) : (
              <div className="divide-y divide-white/10 mt-2">
                {gameMods.map((mod, idx) => (
                  <div
                    key={mod.id}
                    className="py-3.5 flex items-center justify-between gap-4"
                  >
                    <div className="flex items-center gap-3.5 min-w-0">
                      <span className="font-mono text-xs text-[#9e9699] tabular-nums w-7">
                        #{String(idx + 1).padStart(2, '0')}
                      </span>
                      <div className="min-w-0">
                        <div className="text-sm font-semibold text-white truncate">
                          {mod.name}
                        </div>
                        <div className="text-xs font-mono text-[#9e9699] truncate mt-0.5 tabular-nums">
                          {mod.installPath} · v{mod.version} · {mod.sizeMb} MB
                        </div>
                      </div>
                    </div>

                    <div className="flex items-center gap-2 shrink-0">
                      <button
                        type="button"
                        onClick={() => onMoveModOrder(mod.id, 'up')}
                        aria-label={`移动 ${mod.name} 提高加载优先级`}
                        className="p-2 rounded-full bg-white/[0.05] hover:bg-white/12 text-white/80 cursor-pointer"
                      >
                        <ArrowUp className="w-3.5 h-3.5" />
                      </button>
                      <button
                        type="button"
                        onClick={() => onMoveModOrder(mod.id, 'down')}
                        aria-label={`移动 ${mod.name} 降低加载优先级`}
                        className="p-2 rounded-full bg-white/[0.05] hover:bg-white/12 text-white/80 cursor-pointer"
                      >
                        <ArrowDown className="w-3.5 h-3.5" />
                      </button>
                      <button
                        type="button"
                        onClick={() => onToggleMod(mod.id)}
                        className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer min-w-[84px] ${
                          mod.enabled
                            ? 'tiramisu-pill-accent'
                            : 'bg-white/10 text-[#b5aeb0] hover:text-white'
                        }`}
                      >
                        {mod.enabled ? '已启用' : '已禁用'}
                      </button>
                    </div>
                  </div>
                ))}
              </div>
            )}
          </div>

          <div className="pt-3 border-t border-white/10 flex items-center justify-between text-xs text-[#9e9699] font-mono">
            <span>加载方式 · UWP Win32 文件重定向驱动</span>
            <span>沙盒 {devSettings.sandboxId}</span>
          </div>
        </section>
      </div>
    );
  }

  /* ============================================================================
   * 3. TOOLS MENU — Xbox Dev Mode Utilities (Device Portal, AppX Scanner, XInput)
   * ========================================================================== */
  if (activeTab === 'tools') {
    return (
      <div className="grid grid-cols-1 lg:grid-cols-12 gap-4 items-stretch min-h-[540px]">
        {/* Left Rail: Xbox Dev Mode Utility Selector */}
        <aside className="lg:col-span-3 tiramisu-glass rounded-lg p-5 border border-white/10 flex flex-col justify-between gap-4">
          <div className="space-y-2">
            <div className="px-1 mb-3">
              <h1 className="text-[18px] font-bold tracking-tight text-white">
                开发者工具
              </h1>
              <p className="text-xs text-[#9e9699] mt-0.5">
                Xbox Series X∕S 零售机开发模式与 UWP 桥接工具
              </p>
            </div>

            {[
              {
                id: 'devportal',
                label: '设备门户与 SMB',
                sub: '192.168.1.84:11443',
                Icon: Wifi,
              },
              {
                id: 'scanner',
                label: 'AppX 和磁盘扫描',
                sub: '游戏目录索引',
                Icon: FolderOpen,
              },
              {
                id: 'controller',
                label: 'XInput 手柄测试',
                sub: '网页手柄与扳机振动',
                Icon: Gamepad2,
              },
              {
                id: 'shadercache',
                label: '着色器缓存',
                sub: '首次启动时编译',
                Icon: HardDrive,
              },
            ].map((tool) => {
              const active = activeToolPane === tool.id;
              const IconComp = tool.Icon;
              return (
                <button
                  key={tool.id}
                  type="button"
                  onClick={() =>
                    setActiveToolPane(
                      tool.id as 'devportal' | 'scanner' | 'controller' | 'shadercache'
                    )
                  }
                  className={`w-full flex items-center gap-3 px-4 py-3 rounded-2xl text-left transition-colors cursor-pointer ${
                    active
                      ? 'tiramisu-pill-accent'
                      : 'text-[#d5cecc] hover:bg-white/[0.06] hover:text-white'
                  }`}
                >
                  <IconComp className="w-4 h-4 shrink-0" />
                  <div className="min-w-0">
                    <div className="text-xs font-bold truncate">{tool.label}</div>
                    <div
                      className={`text-[11px] font-mono truncate ${
                        active ? 'text-[#171316]/75' : 'text-[#8e8689]'
                      }`}
                    >
                      {tool.sub}
                    </div>
                  </div>
                </button>
              );
            })}
          </div>

          <div className="pt-3 border-t border-white/10">
            <button
              type="button"
              onClick={onOpenNetworkWindow}
              className="w-full py-2.5 px-4 rounded-full bg-white/[0.07] hover:bg-white/12 border border-white/10 text-xs font-semibold text-white cursor-pointer"
            >
              打开网络设置
            </button>
          </div>
        </aside>

        {/* Right Utility Workspace */}
        <section className="lg:col-span-9 tiramisu-glass rounded-lg p-6 border border-white/10 flex flex-col justify-between">
          {activeToolPane === 'devportal' && (
            <div className="space-y-5">
              <div className="flex items-center justify-between border-b border-white/10 pb-4">
                <div>
                  <h2 className="text-xl font-bold text-white">
                    Xbox 设备门户和 SMB 文件服务器
                  </h2>
                  <p className="text-xs text-[#a8a0a3] mt-0.5">
                    从电脑通过局域网向 Xbox 部署 Win32 或 UWP 游戏文件夹
                  </p>
                </div>
                <button
                  type="button"
                  onClick={onOpenNetworkWindow}
                  className="px-4 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
                >
                  配置凭据
                </button>
              </div>

              <div className="divide-y divide-white/10 text-sm">
                <div className="py-3.5 flex items-center justify-between">
                  <div>
                    <div className="font-semibold text-white">Xbox 设备门户 HTTPS 地址</div>
                    <div className="text-xs font-mono text-[#9e9699] mt-0.5">
                      https://192.168.1.84:{devSettings.devPortalPort} （已启用 SSL 证书固定）
                    </div>
                  </div>
                  <button
                    type="button"
                    onClick={() =>
                      onUpdateDevSettings({ devPortalHttps: !devSettings.devPortalHttps })
                    }
                    className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                      devSettings.devPortalHttps
                        ? 'tiramisu-pill-accent'
                        : 'bg-white/10 text-white'
                    }`}
                  >
                    {devSettings.devPortalHttps ? '正在监听' : '已停止'}
                  </button>
                </div>

                <div className="py-3.5 flex items-center justify-between">
                  <div>
                    <div className="font-semibold text-white">SMB 网络共享 (DevelopmentFiles)</div>
                    <div className="text-xs font-mono text-[#9e9699] mt-0.5">
                      共享路径映射至开发目录及游戏目录
                    </div>
                  </div>
                  <button
                    type="button"
                    onClick={() =>
                      onUpdateDevSettings({ smbShareEnabled: !devSettings.smbShareEnabled })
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
                    <div className="font-semibold text-white">本地 FTP 游戏传输服务</div>
                    <div className="text-xs font-mono text-[#9e9699] mt-0.5">
                      ftp://xboxdev@192.168.1.84:{devSettings.ftpPort}/D/Tiramisu/Games
                    </div>
                  </div>
                  <button
                    type="button"
                    onClick={() =>
                      onUpdateDevSettings({ ftpServerEnabled: !devSettings.ftpServerEnabled })
                    }
                    className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                      devSettings.ftpServerEnabled
                        ? 'tiramisu-pill-accent'
                        : 'bg-white/10 text-white'
                    }`}
                  >
                    {devSettings.ftpServerEnabled ? '端口 2121 已启用' : '已禁用'}
                  </button>
                </div>
              </div>
            </div>
          )}

          {activeToolPane === 'scanner' && (
            <div className="space-y-5">
              <div className="flex items-center justify-between border-b border-white/10 pb-4">
                <div>
                  <h2 className="text-xl font-bold text-white">
                    UWP AppX 与 USB 3.2 游戏目录扫描
                  </h2>
                  <p className="text-xs text-[#a8a0a3] mt-0.5">
                    在游戏和应用目录中搜索可执行文件及封面
                  </p>
                </div>
                <div className="flex items-center gap-2">
                  <button
                    type="button"
                    onClick={() =>
                      setScanLog((prev) => [
                        ...prev,
                        `[扫描器] 已建立游戏目录索引，找到 ${allGames.length} 款游戏（已验证 412.6 GB）`,
                      ])
                    }
                    className="px-4 py-2 rounded-full bg-white/10 hover:bg-white/15 text-xs font-semibold text-white cursor-pointer flex items-center gap-1.5"
                  >
                    <RefreshCw className="w-3.5 h-3.5" />
                    <span>重新扫描存储设备</span>
                  </button>
                  <button
                    type="button"
                    onClick={onOpenRegisterPackageWindow}
                    className="px-4 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
                  >
                    手动添加路径
                  </button>
                </div>
              </div>

              <div className="rounded-2xl bg-[#100f14] border border-white/10 p-4 font-mono text-xs text-[#d5cecc] space-y-1.5 max-h-64 overflow-y-auto">
                {scanLog.map((line, i) => (
                  <div key={i} className="flex items-center gap-2">
                    <span className="text-[#cbbab5]">›</span>
                    <span>{line}</span>
                  </div>
                ))}
              </div>
            </div>
          )}

          {activeToolPane === 'controller' && (
            <div className="space-y-5">
              <div className="flex items-center justify-between border-b border-white/10 pb-4">
                <div>
                  <h2 className="text-xl font-bold text-white">
                    Xbox 无线手柄（XInput 与 W3C 手柄接口）
                  </h2>
                  <p className="text-xs text-[#a8a0a3] mt-0.5">
                    开发者模式下 WebView2 和原生游戏的实时输入桥接
                  </p>
                </div>
                <span className="text-xs font-mono text-[#cbbab5] tabular-nums">
                  {gamepadTelemetry.connected
                    ? `已连接设备 ${gamepadTelemetry.id}`
                    : '端口 0 · Xbox 无线手柄已就绪'}
                </span>
              </div>

              <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
                <div className="p-4 rounded-2xl bg-white/[0.03] border border-white/10 space-y-3">
                  <div className="text-xs font-semibold text-[#b5aeb0]">
                    交互式按键传递测试
                  </div>
                  <div className="flex flex-wrap gap-2">
                    {['A', 'B', 'X', 'Y', 'LB', 'RB', 'LT', 'RT', 'D-Pad', 'Menu'].map(
                      (btn) => {
                        const isPressed =
                          simulatedButton === btn ||
                          gamepadTelemetry.pressedButtons.includes(btn);
                        return (
                          <button
                            key={btn}
                            type="button"
                            onClick={() => setSimulatedButton(btn)}
                            className={`px-3.5 py-2 rounded-full text-xs font-bold transition-colors cursor-pointer ${
                              isPressed
                                ? 'tiramisu-pill-accent'
                                : 'bg-white/10 text-white hover:bg-white/15'
                            }`}
                          >
                            {btn}
                          </button>
                        );
                      }
                    )}
                  </div>
                  <p className="text-xs font-mono text-[#9e9699] tabular-nums">
                    最近输入{' '}
                    {gamepadTelemetry.pressedButtons.join(', ') ||
                      simulatedButton ||
                      '暂无（按下手柄按键或点击上方按钮）'}
                  </p>
                </div>

                <div className="p-4 rounded-2xl bg-white/[0.03] border border-white/10 space-y-3 text-xs tabular-nums">
                  <div className="font-semibold text-[#b5aeb0]">
                    模拟摇杆与振动扳机
                  </div>
                  <div className="flex justify-between">
                    <span className="text-[#9e9699]">左摇杆 (LX / LY)</span>
                    <span className="font-mono text-white">
                      {gamepadTelemetry.leftStickX} / {gamepadTelemetry.leftStickY}
                    </span>
                  </div>
                  <div className="flex justify-between">
                    <span className="text-[#9e9699]">右摇杆 (RX / RY)</span>
                    <span className="font-mono text-white">
                      {gamepadTelemetry.rightStickX} / {gamepadTelemetry.rightStickY}
                    </span>
                  </div>
                  <div className="flex justify-between">
                    <span className="text-[#9e9699]">死区阈值</span>
                    <span className="font-mono text-white">
                      {devSettings.controllerDeadzonePct}%
                    </span>
                  </div>
                </div>
              </div>
            </div>
          )}

          {activeToolPane === 'shadercache' && (
            <div className="space-y-5">
              <div className="flex items-center justify-between border-b border-white/10 pb-4">
                <div>
                  <h2 className="text-xl font-bold text-white">
                    着色器缓存
                  </h2>
                  <p className="text-xs text-[#a8a0a3] mt-0.5">
                    游戏运行时，主机会缓存已编译的着色器，后续启动时可直接复用。无需管理预编译包。
                  </p>
                </div>
                <button
                  type="button"
                  onClick={onOpenStorageWindow}
                  className="px-4 py-2 rounded-full tiramisu-pill-accent text-xs font-bold cursor-pointer"
                >
                  打开分区管理窗口
                </button>
              </div>

              <div className="divide-y divide-white/10 text-sm">
                {allGames.slice(0, 5).map((g) => (
                  <div key={g.id} className="py-3 flex items-center justify-between">
                    <div>
                      <div className="font-semibold text-white">{g.title}</div>
                      <div className="text-xs font-mono text-[#9e9699]">
                        首次运行此游戏时生成缓存
                      </div>
                    </div>
                    <span className="text-xs font-mono text-[#cbbab5] tabular-nums">
                      首次启动时
                    </span>
                  </div>
                ))}
              </div>
            </div>
          )}

          <div className="pt-4 border-t border-white/10 flex items-center justify-between text-xs text-[#9e9699] font-mono">
            <span>目标硬件 {devSettings.consoleModel.toUpperCase()}</span>
            <span>UWP 游戏专用模式（示例值 13.5 GB）</span>
          </div>
        </section>
      </div>
    );
  }

  /* ============================================================================
   * 4. SETTINGS MENU — Authentic 2-Column Xbox Console Settings Menu
   * ========================================================================== */
  return (
    <div className="grid grid-cols-1 lg:grid-cols-12 gap-4 items-stretch min-h-[540px]">
      {/* Left Category List */}
      <aside className="lg:col-span-3 tiramisu-glass rounded-lg p-5 border border-white/10 flex flex-col justify-between">
        <div className="space-y-1.5">
          <div className="px-1 mb-3">
            <h1 className="text-[18px] font-bold tracking-tight text-white">
              系统设置
            </h1>
            <p className="text-xs text-[#9e9699] mt-0.5">
              Tiramisu 界面与 Xbox 开发者模式配置
            </p>
          </div>

          {[
            { id: 'sandbox', label: '开发模式与沙盒' },
            { id: 'display', label: '显示、可变刷新率与 HDR' },
            { id: 'controller', label: '手柄与输入' },
            { id: 'shell', label: '主界面外观' },
          ].map((cat) => {
            const active = settingsCategory === cat.id;
            return (
              <button
                key={cat.id}
                type="button"
                onClick={() =>
                  setSettingsCategory(
                    cat.id as 'sandbox' | 'display' | 'controller' | 'shell'
                  )
                }
                className={`w-full flex items-center justify-between px-4 py-3 rounded-full text-xs font-bold transition-colors cursor-pointer ${
                  active
                    ? 'tiramisu-pill-accent'
                    : 'text-[#d5cecc] hover:bg-white/[0.06] hover:text-white'
                }`}
              >
                <span>{cat.label}</span>
              </button>
            );
          })}
        </div>

        <div className="pt-3 border-t border-white/10 text-xs font-mono text-[#9e9699] px-1">
          <div>界面示例 · Tiramisu UWP</div>
          <div className="mt-0.5">架构 · x86_64 · DirectX 12.2</div>
        </div>
      </aside>

      {/* Right Settings Rows */}
      <section className="lg:col-span-9 tiramisu-glass rounded-lg p-6 border border-white/10 flex flex-col justify-between">
        {settingsCategory === 'sandbox' && (
          <div className="divide-y divide-white/10">
            <div className="pb-4">
              <h2 className="text-xl font-bold text-white">Xbox 开发者模式与目标硬件</h2>
              <p className="text-xs text-[#a8a0a3] mt-0.5">
                设置开发模式内存分配和 USB 3.2 NTFS 默认挂载位置
              </p>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">目标主机型号</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  根据主机型号调整默认渲染分辨率和内存上限
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['Xbox Series X', 'Xbox Series S'] as const).map((model) => (
                  <button
                    key={model}
                    type="button"
                    onClick={() =>
                      onUpdateDevSettings({
                        consoleModel: model,
                        outputResolution: model === 'Xbox Series X' ? '2160p 4K' : '1440p QHD',
                      })
                    }
                    className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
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

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">默认游戏安装位置</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  存放 PC 游戏目录和虚拟模组的主要存储卷
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['外接 USB 3.2 (D:\\)', '内置 NVMe (E:\\)'] as const).map((drv) => (
                  <button
                    key={drv}
                    type="button"
                    onClick={() => onUpdateDevSettings({ defaultGamesDrive: drv })}
                    className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                      devSettings.defaultGamesDrive === drv
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {drv}
                  </button>
                ))}
              </div>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">启动时自动挂载 USB 3.2 NTFS 设备</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  模拟对游戏目录的文件系统访问
                </div>
              </div>
              <button
                type="button"
                onClick={() =>
                  onUpdateDevSettings({ autoMountUsb: !devSettings.autoMountUsb })
                }
                className={`px-5 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                  devSettings.autoMountUsb
                    ? 'tiramisu-pill-accent'
                    : 'bg-white/10 text-white'
                }`}
              >
                {devSettings.autoMountUsb ? '已启用' : '已禁用'}
              </button>
            </div>
          </div>
        )}

        {settingsCategory === 'display' && (
          <div className="divide-y divide-white/10">
            <div className="pb-4">
              <h2 className="text-xl font-bold text-white">显示、可变刷新率与 HDMI 2.1 输出</h2>
              <p className="text-xs text-[#a8a0a3] mt-0.5">
                配置 DirectX 12 交换链分辨率、120 Hz 可变刷新率和 HDR10 亮度
              </p>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">交换链输出分辨率</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  传给 CoreWindow 或 SwapChainPanel 的后备缓冲区分辨率
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['2160p 4K', '1440p QHD', '1080p FHD'] as const).map((res) => (
                  <button
                    key={res}
                    type="button"
                    onClick={() => onUpdateDevSettings({ outputResolution: res })}
                    className={`px-3.5 py-1.5 rounded-full text-xs font-bold cursor-pointer tabular-nums ${
                      devSettings.outputResolution === res
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {res}
                  </button>
                ))}
              </div>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">刷新率与可变刷新率上限</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  需支持 HDMI 2.1 或在 Xbox 电视和显示选项中开启 120 Hz
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {([120, 60] as const).map((hz) => (
                  <button
                    key={hz}
                    type="button"
                    onClick={() => onUpdateDevSettings({ refreshRateHz: hz })}
                    className={`px-4 py-1.5 rounded-full text-xs font-bold cursor-pointer tabular-nums ${
                      devSettings.refreshRateHz === hz
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {hz} Hz
                  </button>
                ))}
              </div>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">Xbox 自动 HDR 与 HGIG 色调映射</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  将 DirectX 11/12 的 SDR 画面转换为 10 位 HDR10 Rec.2020
                </div>
              </div>
              <button
                type="button"
                onClick={() => onUpdateDevSettings({ autoHdr: !devSettings.autoHdr })}
                className={`px-5 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                  devSettings.autoHdr ? 'tiramisu-pill-accent' : 'bg-white/10 text-white'
                }`}
              >
                {devSettings.autoHdr ? '开启' : '关闭'}
              </button>
            </div>
          </div>
        )}

        {settingsCategory === 'controller' && (
          <div className="divide-y divide-white/10">
            <div className="pb-4">
              <h2 className="text-xl font-bold text-white">手柄与导航</h2>
              <p className="text-xs text-[#a8a0a3] mt-0.5">
                调整 Xbox 无线手柄摇杆死区和扳机振动
              </p>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">摇杆内部死区</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  向 WebView2 和 XInput 传递数据前过滤轻微漂移
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {[5, 8, 12, 15].map((pct) => (
                  <button
                    key={pct}
                    type="button"
                    onClick={() => onUpdateDevSettings({ controllerDeadzonePct: pct })}
                    className={`px-3.5 py-1.5 rounded-full text-xs font-bold cursor-pointer tabular-nums ${
                      devSettings.controllerDeadzonePct === pct
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {pct}%
                  </button>
                ))}
              </div>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">扳机与手柄振动传递</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  将四电机扳机振动映射到 PC 的 XInput 调用
                </div>
              </div>
              <button
                type="button"
                onClick={() =>
                  onUpdateDevSettings({
                    controllerVibration: !devSettings.controllerVibration,
                  })
                }
                className={`px-5 py-1.5 rounded-full text-xs font-bold cursor-pointer ${
                  devSettings.controllerVibration
                    ? 'tiramisu-pill-accent'
                    : 'bg-white/10 text-white'
                }`}
              >
                {devSettings.controllerVibration ? '已启用' : '已禁用'}
              </button>
            </div>
          </div>
        )}

        {settingsCategory === 'shell' && (
          <div className="divide-y divide-white/10">
            <div className="pb-4">
              <h2 className="text-xl font-bold text-white">主界面外观</h2>
              <p className="text-xs text-[#a8a0a3] mt-0.5">
                选择浏览时精选图片的切换方式。
              </p>
            </div>

            <div className="py-4 flex items-center justify-between gap-4">
              <div>
                <div className="text-sm font-semibold text-white">动态效果</div>
                <div className="text-xs text-[#9e9699] mt-0.5">
                  主界面也会遵循系统的动态效果偏好。
                </div>
              </div>
              <div className="flex items-center gap-1.5 bg-white/[0.05] p-1 rounded-full border border-white/10">
                {(['subtle', 'reduced'] as const).map((mode) => (
                  <button
                    key={mode === 'subtle' ? '轻微' : '减少'}
                    type="button"
                    onClick={() => onUpdateDevSettings({ motion: mode })}
                    aria-pressed={devSettings.motion === mode}
                    className={`px-4 py-1.5 rounded-full text-xs font-bold capitalize cursor-pointer ${
                      devSettings.motion === mode
                        ? 'tiramisu-pill-accent'
                        : 'text-[#d5cecc] hover:text-white'
                    }`}
                  >
                    {mode}
                  </button>
                ))}
              </div>
            </div>
          </div>
        )}

        <div className="pt-4 border-t border-white/10 flex items-center justify-between text-xs text-[#9e9699]">
          <span>更改仅应用于本次预览</span>
          <span className="font-mono text-[#cbbab5]">[B] 返回主页</span>
        </div>
      </section>
    </div>
  );
};
