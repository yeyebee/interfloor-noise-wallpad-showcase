import { readFileSync } from 'node:fs';
import test from 'node:test';
import assert from 'node:assert/strict';
import { runInNewContext } from 'node:vm';

const read = path => readFileSync(new URL('../'+path, import.meta.url), 'utf8');
const card = read('docs/card.html');
const sketch = side => read('firmware/v2/'+side+'/'+side+'.ino');
const scripts = card.match(/<script id="wallpad-model">([\s\S]*?)<\/script>/);
const {newState, tick, lights, command, confirmThanks, doublePress, reboot} = runInNewContext(
  scripts[1] + '\n;({newState,tick,lights,command,confirmThanks,doublePress,reboot})'
);
const packets = result => Array.from(result.frames, row => row[1]);

test('모형의 기준값과 문구가 두 v2 스케치에 남아 있다', () => {
  const s = newState();
  const displayed = new Set();
  s.level = 80;
  for (const key of ['A','B','C']) {
    command(s,key,0);
    for (const msg of [s.top,s.bottom]) {
      displayed.add(msg.title);
      displayed.add(msg.text);
    }
  }
  for (const board of ['upper','lower']) {
    const ino = sketch(board);
    const common = {LINK_RX:10,LINK_TX:11,LINK_BAUD:9600,LED_COUNT:18,LED_PIN:7,
      DEBOUNCE_MS:30,ACK_TIMEOUT:300,MAX_RETRY:3,MSG_HOLD_MS:4000};
    const pins = board==='upper' ? {BTN_CONFIRM:6,DOUBLECLICK_MS:400,NOISE_THRESHOLD:50,
      LEVEL_ATTACK:18,LEVEL_DECAY:1,NOISE_FULLSCALE:500,PIEZO_TICK_MS:30} : {BTN_A:4,BTN_B:5,BTN_C:6};
    for (const [name,n] of Object.entries({...common,...pins})) {
      assert.match(ino,new RegExp('^#define\\s+'+name+'\\s+'+n+'(?:UL)?\\b','m'));
    }
    for (const [,text] of ino.matchAll(/F\("([^"]*[가-힣][^"]*)"\)/g)) {
      if (!text.endsWith(' · 소음 모니터')) assert.ok(displayed.has(text) || card.includes(text),text);
    }
  }
});

test('진동 한 창의 상한과 감쇠, 같은 목표값의 처리', () => {
  assert.equal(tick(0,35),7);
  assert.equal(tick(0,1020),18);
  assert.equal(tick(18,500),36);
  assert.equal(tick(36,500),54);
  assert.equal(tick(95,1020),100);
  assert.equal(tick(50,250),49);
  assert.equal(tick(0,0),0);
});

test('0~100 전체에서 알림과 요청의 수락 경계는 50이다', () => {
  for (let n=0;n<=100;n++) for (const button of ['A','B']) {
    const s=newState();
    s.level=n;
    const r=command(s,button,0);
    assert.equal(r.accepted,n>=50);
    assert.equal(s.upper[button==='A'?0:1],Number(n>=50));
    assert.deepEqual(s.upper,s.lower);
    assert.equal(lights(s,1)[0],n<50?'off':button==='A'?'yellow':'purple');
    assert.equal(lights(s,4000)[0],n<50?'off':'red');
    assert.equal(lights(s,1)[1],'off');
  }
});

test('문서의 여섯 프레임, 감사 후 400ms 이내 확인과 4초 표시', () => {
  const s=newState();
  s.level=50;
  assert.deepEqual(packets(command(s,'B',0)),['<C,B,1,0,0,0*2C>','<K,B,A,0,1,0*55>']);
  s.level=0;
  assert.deepEqual(packets(command(s,'C',8000)),['<C,C,2,0,1,0*2F>','<K,C,A,0,1,1*55>']);
  assert.equal(doublePress(s,8100),false);
  assert.equal(doublePress(s,8501),false);
  assert.equal(doublePress(s,8901),true);
  assert.deepEqual(packets(confirmThanks(s,8901)),['<Z,1,0,1,1*5B>','<z,0,1,1*66>']);
  assert.equal(lights(s,12900)[1],'green');
  assert.equal(lights(s,12901)[1],'off');
  assert.equal(confirmThanks(s,13000).frames.length,0);
  assert.deepEqual([...s.lower],[0,1,1]);
});

test('감사 기회는 쌓이지 않고 소음이 사라져도 유지된다', () => {
  const s=newState();
  assert.equal(command(s,'C',0).accepted,false);
  s.level=80;
  command(s,'A',100);
  command(s,'B',200);
  s.level=0;
  assert.equal(command(s,'C',100000).accepted,true);
  assert.equal(command(s,'C',100500).accepted,false);
  assert.deepEqual([...s.upper],[1,1,1]);
});

test('첫 응답 유실 시 한 번만 처리하고 확인도 한 번만 켠다', () => {
  const s=newState();
  s.level=90;
  const r=packets(command(s,'B',0,'loss'));
  assert.equal(r.length,4);
  assert.deepEqual(r.slice(0,2),r.slice(2));
  assert.equal(s.lower[1],1);
  assert.equal(s.top.until,4000);
  command(s,'C',500);
  const z=packets(confirmThanks(s,900,'loss'));
  assert.deepEqual(z.slice(0,2),z.slice(2));
  assert.equal(s.greenUntil,4900);
  assert.equal(s.canConfirm,false);
});

test('연결 끊김은 최초 포함 네 번 전송하며 확인 권한을 보존한다', () => {
  const s=newState();
  s.level=80;
  assert.equal(command(s,'A',0,'offline').frames.length,4);
  assert.equal(s.upper[0],0);
  assert.equal(s.bottom.title,'통신 오류');
  command(s,'A',2000);
  command(s,'C',2500);
  assert.equal(confirmThanks(s,3000,'offline').frames.length,4);
  assert.equal(s.canConfirm,true);
  assert.equal(confirmThanks(s,5000).accepted,true);
});

test('한쪽만 재시작하면 다음 교환에서 횟수는 복구되고 위층의 감사 조건은 사라진다', () => {
  const s=newState();
  s.level=80;
  command(s,'B',0);
  reboot(s,'lower');
  assert.equal(s.lower[1],0);
  assert.equal(command(s,'A',2000).accepted,true);
  assert.deepEqual([...s.lower],[1,1,0]);
  reboot(s,'upper');
  assert.equal(command(s,'C',4500).accepted,false);
  assert.deepEqual([...s.upper],[1,1,0]);
  reboot(s,'upper');
  reboot(s,'lower');
  assert.deepEqual([...s.lower],[0,0,0]);
  assert.deepEqual(s.upper,s.lower);
});

test('아래층 재부팅 후 같은 순번이 1.5초 안에 겹치는 경우', () => {
  const s=newState();
  s.level=60;
  command(s,'B',0);
  reboot(s,'lower');
  command(s,'B',200);
  assert.equal(s.upper[1],1);
  reboot(s,'lower');
  command(s,'B',1500);
  assert.equal(s.upper[1],2);
});
