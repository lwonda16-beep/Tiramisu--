import { Wifi } from 'lucide-react';
import type { NavTabId } from '../utils/dashboardLogic';

interface TopNavigationProps {
  activeTab: NavTabId;
  onSelectTab: (tab: NavTabId) => void;
  onOpenHome: () => void;
  onOpenNetworkModal: () => void;
  onOpenArchModal: () => void;
}

const NAV_ITEMS: readonly [NavTabId, string][] = [
  ['home', '主页'], ['library', '游戏库'], ['mods', '模组'], ['tools', '工具'], ['settings', '设置'],
];

export function TopNavigation({ activeTab, onSelectTab, onOpenHome, onOpenNetworkModal, onOpenArchModal }: TopNavigationProps) {
  return (
    <header className="app-bar">
      <div className="app-bar-inner">
        <button type="button" className="wordmark" onClick={onOpenHome} aria-label="Tiramisu 主页">
          <span className="brand-mark" aria-hidden="true"><i /><i /><i /></span>
          Tiramisu
        </button>
        <nav className="app-nav" aria-label="主界面导航">
          {NAV_ITEMS.map(([id, label]) => (
            <button type="button" key={id} aria-current={activeTab === id ? 'page' : undefined}
              onClick={() => onSelectTab(id)}>{label}</button>
          ))}
        </nav>
        <div className="app-bar-tools">
          <button type="button" className="icon-action" onClick={onOpenNetworkModal} aria-label="网络设置">
            <Wifi size={19} />
          </button>
          <button type="button" className="icon-action" onClick={onOpenArchModal} aria-label="主机详情">
            <img className="status-logo" src="/assets/tiramisu/avatar_bear.png" alt="" />
          </button>
        </div>
      </div>
    </header>
  );
}
