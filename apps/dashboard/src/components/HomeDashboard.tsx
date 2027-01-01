import { ArrowRight, ChevronLeft, ChevronRight, HardDrive, Layers3, List, Play, Settings2 } from 'lucide-react';
import type { GameItem } from '../utils/dashboardLogic';
import { calculateStorageMetrics } from '../utils/dashboardLogic';

interface HomeDashboardProps {
  game: GameItem;
  recent: readonly GameItem[];
  libraryCount: number;
  storage: ReturnType<typeof calculateStorageMetrics>;
  selected: number;
  select: (index: number) => void;
  play: (game: GameItem) => void;
  openChapters: () => void;
  openConfig: () => void;
  openLibrary: () => void;
  openStorage: () => void;
}

export function HomeDashboard({
  game, recent, libraryCount, storage, selected, select, play,
  openChapters, openConfig, openLibrary, openStorage,
}: HomeDashboardProps) {
  const title = game.title.includes(':') ? game.title.split(':', 1)[0] : game.title;
  const subtitle = game.title.startsWith(title + ':') ? game.title.slice(title.length + 2) : undefined;
  return (
    <main className="home">
      <div className="home-layout">
        <section className="feature" aria-labelledby="feature-title">
          <img key={game.id} className={'feature-art feature-art--' + game.id} src={game.heroImage} alt="" />
          <div className="feature-copy">
            <p className="feature-label">精选推荐</p>
            <div>
              <h1 id="feature-title">{title}</h1>
              {subtitle && <p className="feature-subtitle">{subtitle}</p>}
              <p className="feature-meta">上次游玩 {game.lastPlayed}</p>
            </div>
            <div className="feature-actions">
              <button type="button" className="control control--primary" onClick={() => play(game)}>
                <Play size={17} fill="currentColor" /> 开始
              </button>
              <button type="button" className="control control--icon" aria-label="即时存档与章节" onClick={openChapters}>
                <List size={19} />
              </button>
              <button type="button" className="control control--icon" aria-label="游戏启动设置" onClick={openConfig}>
                <Settings2 size={18} />
              </button>
            </div>
          </div>
          <div className="feature-paging" aria-label="精选游戏">
            <button type="button" aria-label="上一款精选游戏" onClick={() => select((selected - 1 + recent.length) % recent.length)}>
              <ChevronLeft size={18} />
            </button>
            <span>{selected + 1} / {recent.length}</span>
            <button type="button" aria-label="下一款精选游戏" onClick={() => select((selected + 1) % recent.length)}>
              <ChevronRight size={18} />
            </button>
          </div>
        </section>
        <aside className="home-summary" aria-label="游戏库与存储">
          <button type="button" className="summary-item" onClick={openLibrary}>
            <span className="summary-label"><Layers3 size={17} /> 游戏库 <ArrowRight size={16} /></span>
            <span className="summary-value">{libraryCount}</span>
            <span className="summary-note">游戏库中的游戏</span>
          </button>
          <button type="button" className="summary-item" onClick={openStorage}>
            <span className="summary-label"><HardDrive size={17} /> 存储 <ArrowRight size={16} /></span>
            <span className="summary-value">{storage.usedGb} <small>GB 已用</small></span>
            <span className="storage-track" aria-hidden="true"><span style={{ width: storage.percentage + '%' }} /></span>
            <span className="summary-note">{storage.freeGb} GB 可用</span>
          </button>
        </aside>
      </div>
      <section className="recent" aria-labelledby="recent-heading">
        <div className="section-heading">
          <h2 id="recent-heading">继续游戏</h2>
          <button type="button" className="text-action" onClick={openLibrary}>查看游戏库 <ArrowRight size={16} /></button>
        </div>
        <div className="recent-grid">
          {recent.map((item, index) => (
            <button key={item.id} type="button" className="game-tile" aria-pressed={selected === index}
              onClick={() => selected === index ? play(item) : select(index)}>
              <div className="game-tile-art"><img src={item.cardImage} alt="" /></div>
              <span className="game-tile-title">{item.title}</span>
              <span className="game-tile-meta">{item.lastPlayed}</span>
            </button>
          ))}
        </div>
      </section>
    </main>
  );
}
