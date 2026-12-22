import { useEffect, useRef, useState } from "react";
import { Check, LogIn, MessageCircle, Play, UserPlus } from "lucide-react";
import { toast } from "sonner";
import { Button } from "@/components/ui/button";
import { Group, Row } from "@/components/ui/group";
import { PanelWrap } from "./panel-wrap";
import { Switch } from "@/components/ui/switch";
import { useT } from "@/i18n";
import { playNow } from "@/features/library/primary-action";
import { run, useStore } from "@/lib/store";
import type { Action, ModsView, MurchatFriend } from "@/lib/types";
import { cn } from "@/lib/utils";

/** The LinkoArts build's project, for "Play together". */
function linkoRepo(): string | null {
  const snap = useStore.getState().snap;
  return (
    snap?.list.items.find((p) => p.repo.endsWith("/LinkoArts-build"))?.repo ??
    snap?.selected ??
    null
  );
}

/** MurCHAT on this PC: the link, the name, the friends and the party (src-tauri/src/launcher/murchat.rs). */
export function MurchatPanel({
  mods,
  onChange,
  multiReady,
  bare = false,
}: {
  mods: ModsView;
  onChange: (view: ModsView) => void;
  multiReady: boolean;
  /** Inside the online section: its rows only, the one switch connects and lets go. */
  bare?: boolean;
}) {
  const t = useT();
  const m = mods.murchat;
  const [chosen, setChosen] = useState<string[]>([]);
  const act = async (
    what: Extract<Action, { type: "murchat" }>["what"],
    extra: { on?: boolean; ids?: string[] } = {},
  ) => {
    const view = await run<ModsView>({ type: "murchat", what, ...extra });
    if (view) onChange(view);
  };
  const stateText =
    (t(`mods.murchat.state.${m.state}` as never) as string) || m.state;
  const toggle = (id: string) =>
    setChosen((c) => (c.includes(id) ? c.filter((x) => x !== id) : [...c, id]));
  const inviteChosen = async (play: boolean) => {
    await act("invite", { ids: chosen });
    setChosen([]);
    const running = useStore.getState().snap?.job.running;
    const repo = linkoRepo();
    if (play && !running && repo) await playNow(repo);
  };
  return (
    <PanelWrap
      bare={bare}
      title={t("mods.murchat.title")}
      description={t("mods.murchat.description")}
    >
      <Row
        label={
          bare ? t("mods.murchat.stateLabel", { state: stateText }) : stateText
        }
        hint={
          m.me ? (
            <span className="mt-1 flex items-center gap-2">
              <Avatar src={m.me.avatar} name={m.me.name} />
              {t("mods.murchat.me", { name: `${m.me.name}#${m.me.tag}` })}
            </span>
          ) : undefined
        }
      >
        {bare ? (
          ["revoked", "denied"].includes(m.state) && (
            <Button
              size="sm"
              variant="primary"
              onClick={() => void act("connect")}
            >
              <MessageCircle className="size-4" /> {t("mods.murchat.connect")}
            </Button>
          )
        ) : m.wanted || m.state === "on" ? (
          <Button size="sm" onClick={() => void act("disconnect")}>
            {t("mods.murchat.disconnect")}
          </Button>
        ) : (
          <Button
            size="sm"
            variant="primary"
            onClick={() => void act("connect")}
          >
            <MessageCircle className="size-4" /> {t("mods.murchat.connect")}
          </Button>
        )}
      </Row>
      {m.web?.stage === "on" && m.web.me && (
        <Row
          label={t("mods.murchat.web.title")}
          hint={t("mods.murchat.me", { name: `${m.web.me.name}#${m.web.me.tag}` })}
        >
          <Button size="sm" onClick={() => void run({ type: "murchat_web", what: "sign_out" })}>
            {t("mods.murchat.web.signOut")}
          </Button>
        </Row>
      )}
      {m.state === "on" && (
        <>
          <Row
            label={t("mods.murchat.nick")}
            hint={
              m.me?.handle
                ? t("mods.murchat.nickHint", { handle: m.me.handle })
                : undefined
            }
          >
            <Switch
              checked={m.use_nick}
              onCheckedChange={(on) => void act("nick", { on })}
              aria-label={t("mods.murchat.nick")}
            />
          </Row>
          <Row
            stacked
            label={t("mods.murchat.friends")}
            hint={
              multiReady
                ? t("mods.murchat.partyHint")
                : t("mods.murchat.needMulti")
            }
          >
            <div className="w-full">
              {m.friends.length === 0 ? (
                <p className="text-secondary text-fg-3">
                  {t("mods.murchat.noFriends")}
                </p>
              ) : (
                <ul className="divide-y divide-line overflow-hidden rounded-lg border border-line">
                  {m.friends.map((f) => (
                    <FriendRow
                      key={f.id}
                      friend={f}
                      ticked={chosen.includes(f.id)}
                      onTick={() => toggle(f.id)}
                      disabled={!multiReady}
                      onJoin={
                        multiReady
                          ? () => void act("join_friend", { ids: [f.id] })
                          : undefined
                      }
                    />
                  ))}
                </ul>
              )}
              {(m.players?.length ?? 0) > 0 && (
                <>
                  <p className="mt-4 mb-2 text-secondary font-medium text-fg-2">
                    {t("mods.murchat.fromServers")}
                  </p>
                  <ul className="divide-y divide-line overflow-hidden rounded-lg border border-line">
                    {m.players!.map((f) => (
                      <FriendRow
                        key={f.id}
                        friend={f}
                        ticked={chosen.includes(f.id)}
                        onTick={() => toggle(f.id)}
                        disabled={!multiReady}
                        onJoin={
                          multiReady
                            ? () => void act("join_friend", { ids: [f.id] })
                            : undefined
                        }
                      />
                    ))}
                  </ul>
                </>
              )}
              {m.asked_in && (
                <p className="mt-2 text-secondary text-fg-3">
                  {m.asked_in.let_in
                    ? t("mods.murchat.askedIn", { from: m.asked_in.from })
                    : t("mods.murchat.askedInNo", { from: m.asked_in.from })}
                </p>
              )}
              {multiReady && m.friends.length > 0 && (
                <div className="mt-3 flex flex-wrap items-center gap-2">
                  <Button
                    size="sm"
                    variant="primary"
                    disabled={chosen.length === 0}
                    onClick={() => void inviteChosen(true)}
                  >
                    <Play className="size-4" /> {t("mods.murchat.playTogether")}
                  </Button>
                  <Button
                    size="sm"
                    disabled={chosen.length === 0}
                    onClick={() => void inviteChosen(false)}
                  >
                    <UserPlus className="size-4" />{" "}
                    {t("mods.murchat.inviteChosen")}
                  </Button>
                  {m.friends.some((f) => f.invite) && (
                    <Button
                      size="sm"
                      variant="ghost"
                      onClick={() => void act("clear_party")}
                    >
                      {t("mods.murchat.clearParty")}
                    </Button>
                  )}
                  {chosen.length > 0 && (
                    <span className="text-secondary text-fg-3">
                      {t("mods.murchat.chosen", { n: chosen.length })}
                    </span>
                  )}
                </div>
              )}
            </div>
          </Row>
        </>
      )}
      {m.waiting && (
        <div className="px-4 py-2 text-secondary text-warn">
          {t("mods.murchat.waiting", { why: m.waiting })}
        </div>
      )}
      {m.error && (
        <div className="px-4 py-2 text-secondary text-fg-3">{m.error}</div>
      )}
    </PanelWrap>
  );
}

/** The developer's crash reports and game logs: through MurCHAT when it is connected, straight to
 * the LinkoArts server otherwise. On the Mods page whether online is on or not, so a player
 * without MurCHAT can turn them off too. */
export function ReportsPanel({
  mods,
  onChange,
}: {
  mods: ModsView;
  onChange: (view: ModsView) => void;
}) {
  const t = useT();
  const m = mods.murchat;
  const act = async (what: Extract<Action, { type: "murchat" }>["what"]) => {
    const view = await run<ModsView>({ type: "murchat", what });
    if (view) onChange(view);
  };
  return (
    <Group
      title={t("mods.murchat.reportsGroup.title")}
      description={t("mods.murchat.reportsGroup.description")}
    >
        <Row
          stacked
          label={t("mods.murchat.reports.title")}
          hint={t("mods.murchat.reports.hint")}
        >
          <div className="flex flex-wrap items-center gap-2">
            {(["ask", "always", "never"] as const).map((r) => (
              <Button
                key={r}
                size="sm"
                variant={m.reports === r ? "primary" : "secondary"}
                onClick={() => void act(`reports_${r}`)}
              >
                {t(`mods.murchat.reports.${r}`)}
              </Button>
            ))}
            <Button
              size="sm"
              variant="ghost"
              onClick={() => void act("reports_delete")}
            >
              {t("mods.murchat.reports.deleteMine")}
            </Button>
            {m.test && (
              <Button
                size="sm"
                variant="danger"
                onClick={() => void act("simulate_crash")}
              >
                {t("mods.murchat.reports.simulate")}
              </Button>
            )}
            {m.report_state && (
              <span className="text-secondary text-fg-3">
                {m.report_state.startsWith("failed:")
                  ? t("mods.murchat.reports.state.failed", {
                      why: m.report_state.slice(7),
                    })
                  : (t(
                      `mods.murchat.reports.state.${m.report_state}` as never,
                    ) as string)}
              </span>
            )}
          </div>
        </Row>
        <Row
          stacked
          label={t("mods.murchat.sessions.title")}
          hint={t("mods.murchat.sessions.hint")}
        >
          <div className="flex flex-wrap items-center gap-2">
            {(["ask", "always", "never"] as const).map((r) => (
              <Button
                key={r}
                size="sm"
                variant={(m.sessions ?? "ask") === r ? "primary" : "secondary"}
                onClick={() => void act(`sessions_${r}`)}
              >
                {t(`mods.murchat.reports.${r}`)}
              </Button>
            ))}
          </div>
        </Row>
    </Group>
  );
}

/** A MurCHAT picture (or the name's first letter) with the status dot in its corner. */
function Avatar({
  src,
  name,
  dot,
  size = "size-7",
}: {
  src?: string | null;
  name: string;
  dot?: string;
  size?: string;
}) {
  return (
    <span className={cn("relative shrink-0", size)}>
      {src ? (
        <img
          src={src}
          alt=""
          className={cn("rounded-full object-cover", size)}
        />
      ) : (
        <span
          className={cn(
            "flex items-center justify-center rounded-full bg-fill-3 text-secondary font-semibold text-fg-2",
            size,
          )}
        >
          {name.slice(0, 1).toUpperCase()}
        </span>
      )}
      {dot && (
        <span
          className={cn(
            "absolute -right-0.5 -bottom-0.5 size-2.5 rounded-full ring-2 ring-[var(--color-bg,#0c0b10)]",
            dot,
          )}
        />
      )}
    </span>
  );
}

function FriendRow({
  friend: f,
  ticked,
  onTick,
  disabled,
  onJoin,
}: {
  friend: MurchatFriend;
  ticked: boolean;
  onTick: () => void;
  disabled: boolean;
  /** Ask to join their open lobby. */
  onJoin?: () => void;
}) {
  const t = useT();
  const dot = f.playing
    ? "bg-accent"
    : f.status === "online"
      ? "bg-ok"
      : f.status === "offline"
        ? "bg-fg-4"
        : "bg-warn";
  const status = f.via
    ? t("mods.murchat.via", { server: f.via })
    : f.playing
      ? t("mods.murchat.status.playing")
      : (t(`mods.murchat.status.${f.status}` as never) as string) || f.status;
  const invite = f.invite
    ? (t(`mods.murchat.invite.${f.invite.split(":")[0]}` as never) as string) ||
      f.invite
    : null;
  const joinKey = f.join ? f.join.replace(":", "_") : null;
  const joinText = joinKey
    ? (t(`mods.murchat.joinState.${joinKey}` as never) as string) ||
      (t("mods.murchat.joinState.failed", { why: f.join!.slice(7) }) as string)
    : null;
  const canJoin =
    onJoin && f.joinable && (f.playing || f.via) && f.join !== "asking";
  return (
    <li className="flex items-center">
      <button
        type="button"
        disabled={disabled}
        onClick={onTick}
        className={cn(
          "flex min-w-0 flex-1 items-center gap-3 px-3 py-2 text-left transition-colors hover:bg-fill-1 disabled:opacity-60",
          ticked && "bg-fill-2",
        )}
      >
        <span
          className={cn(
            "flex size-4 shrink-0 items-center justify-center rounded border border-line",
            ticked && "border-accent bg-accent text-on-accent",
          )}
        >
          {ticked && <Check className="size-3" />}
        </span>
        <Avatar src={f.avatar} name={f.name} dot={dot} />
        <span className="min-w-0 flex-1 truncate text-body text-fg">
          {f.name}
        </span>
        <span className="shrink-0 text-secondary text-fg-3">
          {joinText ?? invite ?? status}
        </span>
      </button>
      {canJoin && (
        <Button size="sm" className="mx-2 shrink-0" onClick={onJoin}>
          <LogIn className="size-3.5" /> {t("mods.murchat.joinFriend")}
        </Button>
      )}
    </li>
  );
}

/** Over every page: after a crash, or a game that ended, the question whether its log goes to the
 * developer. One "Always send" is for both kinds, and nothing is asked again; each can be turned
 * off on the Mods page. "Not now" asks again next time. */
export function MurchatReportAsk() {
  const t = useT();
  const ask = useStore((s) => s.snap?.murchat?.report_ask ?? null);
  const seen = useRef<number | null>(null);
  useEffect(() => {
    if (!ask || seen.current === ask.seq) return;
    seen.current = ask.seq;
    toast(t("mods.murchat.reports.question"), {
      description: t("mods.murchat.reports.what", { summary: ask.summary }),
      duration: Infinity,
      action: {
        label: t("mods.murchat.reports.send"),
        onClick: () => void run({ type: "murchat", what: "reports_always" }),
      },
      cancel: {
        label: t("mods.murchat.reports.skip"),
        onClick: () => void run({ type: "murchat", what: "report_drop" }),
      },
    });
  }, [ask, t]);
  // After a game that ended without a crash: its log, for the recommended settings of each card.
  const session = useStore((s) => s.snap?.murchat?.session_ask ?? null);
  const seenSession = useRef<number | null>(null);
  useEffect(() => {
    if (!session || seenSession.current === session.seq) return;
    seenSession.current = session.seq;
    toast(t("mods.murchat.sessions.question"), {
      description: t("mods.murchat.sessions.what", { summary: session.summary }),
      duration: Infinity,
      action: {
        label: t("mods.murchat.sessions.always"),
        onClick: () => void run({ type: "murchat", what: "sessions_always" }),
      },
      cancel: {
        label: t("mods.murchat.sessions.skip"),
        onClick: () => void run({ type: "murchat", what: "session_drop" }),
      },
    });
  }, [session, t]);
  return null;
}

/** Over every page: an invite taken in MurCHAT starts the game when it does not run (the lobby is
 * already in the multiplayer's settings; a running game takes it within a second). */
export function MurchatJoin() {
  const t = useT();
  const join = useStore((s) => s.snap?.murchat?.join ?? null);
  const installedBuild = useStore((s) => s.snap?.linko?.installed ?? null);
  const asked = useRef<number | null>(null);
  const done = useRef<number | null>(null);
  const waitBuild = useRef(false);
  useEffect(() => {
    if (!join) return;
    const id = `murchat-join-${join.seq}`;
    // The question, once per invite: nothing changes until the player says yes.
    if (join.state === "ask" && asked.current !== join.seq) {
      asked.current = join.seq;
      toast(
        join.from
          ? t("mods.murchat.ask.title", { from: join.from })
          : t("mods.murchat.ask.titleNoName"),
        {
          id,
          description: t("mods.murchat.ask.text"),
          duration: Infinity,
          action: {
            label: t("mods.murchat.ask.yes"),
            onClick: () => void run({ type: "murchat", what: "join_yes" }),
          },
          cancel: {
            label: t("mods.murchat.ask.no"),
            onClick: () => void run({ type: "murchat", what: "join_no" }),
          },
        },
      );
    }
    if (join.state === "installing")
      toast.loading(t("mods.murchat.ask.installing"), { id });
    if (join.state.startsWith("failed:") && done.current !== join.seq) {
      done.current = join.seq;
      toast.error(t("mods.murchat.ask.failed", { why: join.state.slice(7) }), {
        id,
      });
    }
    // Ready: the lobby is in the multiplayer; the game starts (with the player's own settings),
    // after the build itself when it is not installed yet.
    if (join.state === "ready" && done.current !== join.seq) {
      done.current = join.seq;
      const snap = useStore.getState().snap;
      const repo = linkoRepo();
      if (snap?.job.running) {
        toast.success(t("mods.murchat.ask.joinedRunning"), { id });
      } else if (repo && !snap?.linko?.installed) {
        waitBuild.current = true;
        toast.loading(t("mods.murchat.ask.installingBuild"), { id });
        void run({ type: "install", repo });
      } else if (repo) {
        toast.success(t("mods.murchat.ask.starting"), { id });
        void playNow(repo);
      }
    }
  }, [join, t]);
  // The build came: now the game starts.
  useEffect(() => {
    if (!waitBuild.current || !installedBuild) return;
    waitBuild.current = false;
    const repo = linkoRepo();
    if (repo) void playNow(repo);
  }, [installedBuild]);
  return null;
}
