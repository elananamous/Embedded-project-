%% CSEN701 - Milestone 3 - Team 74 - "The Neural Calibrator"
% Builds the Stateflow model MS_03_Team_74_Diagram.slx (updated statechart).
%
% How to use (MATLAB Online or desktop, Simulink + Stateflow):
%   1. Run this script. The model is built, simulated for 20 s and saved as
%      MS_03_Team_74_Diagram.slx in the current folder.
%   2. The Scope window shows the outputs as graphs (LED code, servo angle,
%      motor command, grip force) for one complete successful round.
%
% The chart matches the firmware's game statechart (app/game_logic.c):
%   Locked -> Listening (Speak) -> Recognising (clip sent to the laptop AI)
%     -> Welcome (correct) | back to Locked (wrong / unclear / 10 s timeout)
%   Welcome -> Session (Start). Session = 4 parallel regions:
%     Controller  Adjust -> Hold -> Won | Lost -> LostDone ; PLAY AGAIN sends RESET
%     Gripper     Manual (Closing / Idle / Opening) -> Releasing -> Released
%     LED         Red -> Blue -> Green | FailFlash (FlashRed <-> FlashYellow)
%     Motor       Stopped -> Release_CW -> Stopped (no motor on failure: the
%                 reward chute would drop a coin - team decision)
%   RESET (PLAY AGAIN) ends the Session -> Locked (the riddle again).
%
% Concepts:
%   HIERARCHY     Session > regions > Manual / FailFlash > leaf states
%   ORTHOGONALITY Session is a parallel (AND) state with 4 regions
%   CONCURRENCY   the 4 regions are active at the same time
%   BROADCASTING  send(IN_ZONE), send(WIN), send(LOSE), send(RESET)
%
% Test inputs (From Workspace blocks, one successful round):
%   speak pulse 1 s, AI verdict "correct" (ai = 1) at 4 s, start at 5 s,
%   CLOSE held 6-9 s while the force ramps to 250, PLAY AGAIN at 17 s.
%   ai codes: 0 none, 1 correct, 2 wrong, 3 unclear.
% Outputs: led (0 off, 1 red, 2 blue, 3 green, 4 yellow, 5 purple/listening),
%          servo_deg (180 = open, 0 = closed, as GRIP_OPEN/CLOSED_DEG in config.h),
%          motor (% , + = CW, - = CCW).
% Hold: enter when |force - 250| <= 5, fail when |force - 250| > 15
%       (target GRIP_TARGET_UNITS = 250 in config.h)
%       (GRIP_TOL_ENTER / GRIP_TOL_HOLD: the FSR drifts ~13 units held still).

modelName = 'MS_03_Team_74_Diagram';
chartName = 'Neural_Calibrator';

%% Fresh model with one Stateflow chart
if bdIsLoaded(modelName), close_system(modelName, 0); end
if exist([modelName '.slx'], 'file'), delete([modelName '.slx']); end
sfnew(modelName);
set_param([modelName '/Chart'], 'Name', chartName);
ch = find(sfroot, '-isa', 'Stateflow.Chart', 'Path', [modelName '/' chartName]);
ch.ActionLanguage = 'MATLAB';
ch.ChartUpdate    = 'DISCRETE';
ch.SampleTime     = '0.05';

%% Data
inNames = {'speak', 'start', 'again', 'arrow', 'force', 'ai'};
for k = 1:numel(inNames), addData(ch, inNames{k}, 'Input', ''); end
addData(ch, 'led',       'Output', '0');
addData(ch, 'servo_deg', 'Output', '180');
addData(ch, 'motor',     'Output', '0');
addData(ch, 'angle',     'Local',  '180');

%% Local events (broadcast with send)
for ev = {'IN_ZONE', 'WIN', 'LOSE', 'RESET'}
    e = Stateflow.Event(ch);
    e.Name  = ev{1};
    e.Scope = 'Local';
end

%% Top level (exclusive): the riddle, then the Session
locked = addState(ch, sprintf('Locked\nentry: led = 0;\nmotor = 0;\nangle = 180;\nservo_deg = angle;'), [30 40 180 100]);
listen = addState(ch, sprintf('Listening\nentry: led = 5;'), [30 200 180 55]);
recog  = addState(ch, sprintf('Recognising\nentry: led = 0;'), [30 320 180 55]);
welcome = addState(ch, sprintf('Welcome\nentry: led = 0;'), [30 450 180 55]);
session = addState(ch, 'Session', [260 30 1000 640]);
session.Decomposition = 'PARALLEL_AND';

addDefault(ch, locked);
addTrans(ch, locked,  listen,  '[speak == 1]',     6, 0, [125 160]);
addTrans(ch, listen,  recog,   'after(2.5,sec)',   6, 0, [125 280]);
addTrans(ch, recog,   welcome, '[ai == 1]',        6, 0, [125 410]);
addTrans(ch, recog,   locked,  '[ai == 2 || ai == 3]', 10, 8, [2 230]);
addTrans(ch, recog,   locked,  'after(10,sec)',    2, 4, [215 230]);
addTrans(ch, welcome, session, '[start == 1]',     3, 9, [215 455]);
addTrans(ch, session, locked,  'RESET',            11, 2, [215 60]);

%% Region 1: Controller - the game logic, BROADCASTS the events
ctrl  = addState(session, 'Controller', [275 50 225 605]);
adj   = addState(ctrl, sprintf('Adjust\nentry: led = 1;'), [290 100 195 55]);
holdS = addState(ctrl, sprintf('Hold\nentry:\n send(IN_ZONE);'), [290 220 195 60]);
won   = addState(ctrl, sprintf('Won\nentry:\n send(WIN);'), [282 350 95 70]);
lost  = addState(ctrl, sprintf('Lost\nentry:\n send(LOSE);'), [392 350 95 70]);
ldone = addState(ctrl, 'LostDone', [392 470 95 55]);     % page shows TRY AGAIN
fin   = addState(ctrl, 'Finished', [330 580 120 45]);
addDefault(ctrl, adj);
addTrans(ctrl, adj,   holdS, '[arrow == 0 && abs(force - 250) <= 5]', 6, 0, [395 170]);
addTrans(ctrl, holdS, won,   'after(5,sec)',                         7, 0, [290 305]);
addTrans(ctrl, holdS, lost,  '[abs(force - 250) > 15]',     5, 0, [420 295]);
addTrans(ctrl, lost,  ldone, 'after(5,sec)',                         6, 0, [440 440]);
addTrans(ctrl, won,   fin,   sprintf('[again == 1]\n{send(RESET);}'), 6, 11, [285 500]);
addTrans(ctrl, ldone, fin,   sprintf('[again == 1]\n{send(RESET);}'), 6, 1, [400 535]);

%% Region 2: Gripper - servo, with the nested super-state Manual
grip   = addState(session, 'Gripper', [515 50 225 605]);
manual = addState(grip, 'Manual', [525 95 205 340]);
closing = addState(manual, sprintf('Closing\nduring:\n angle = max(angle - 1, 0);\n servo_deg = angle;'), [555 125 165 70]);
idle    = addState(manual, 'Idle', [555 255 165 40]);
opening = addState(manual, sprintf('Opening\nduring:\n angle = min(angle + 1, 180);\n servo_deg = angle;'), [555 355 165 70]);
releasing = addState(grip, 'Releasing', [525 470 205 50]);   % 5 s while the LED flashes
released  = addState(grip, sprintf('Released\nentry: angle = 180;\n servo_deg = angle;'), [525 575 205 60]);
addDefault(grip, manual);
addDefaultLeft(manual, idle);
addTrans(manual, idle,    closing, '[arrow == 1]',  1, 5,  [655 215]);
addTrans(manual, closing, idle,    '[arrow == 0]',  7, 11, [570 215]);
addTrans(manual, idle,    opening, '[arrow == -1]', 5, 1,  [655 315]);
addTrans(manual, opening, idle,    '[arrow == 0]',  11, 7, [570 315]);
addTrans(grip, manual, releasing, 'LOSE', 6, 0, [635 447]);
addTrans(grip, releasing, released, 'after(5,sec)', 6, 0, [635 545]);

%% Region 3: LED - reacts to the broadcast events
ledR  = addState(session, 'LED', [755 50 225 605]);
red   = addState(ledR, sprintf('Red\nentry: led = 1;'),  [785 110 165 55]);
blue  = addState(ledR, sprintf('Blue\nentry: led = 2;'), [785 240 165 55]);
green = addState(ledR, sprintf('Green\nentry:\n led = 3;'), [762 380 80 60]);
flash = addState(ledR, 'FailFlash', [850 380 125 230]);
fRed  = addState(flash, sprintf('FlashRed\nentry: led = 1;'),    [860 420 105 45]);
fYel  = addState(flash, sprintf('FlashYellow\nentry: led = 4;'), [860 545 105 45]);
addDefault(ledR, red);
addDefault(flash, fRed);         % from above: on the left it would start inside Green
addTrans(ledR, red,  blue,  'IN_ZONE', 6, 0, [872 192]);
addTrans(ledR, blue, green, 'WIN',     7, 0, [780 330]);
addTrans(ledR, blue, flash, 'LOSE',    5, 0, [925 330]);
addTrans(flash, fRed, fYel, 'after(0.2,sec)', 7, 11, [868 483]);
addTrans(flash, fYel, fRed, 'after(0.2,sec)', 1, 5,  [890 512]);

%% Region 4: Motor - reward chute, reacts to the broadcast events
mot     = addState(session, 'Motor', [995 50 255 605]);
stopped = addState(mot, sprintf('Stopped\nentry: motor = 0;'), [1055 110 140 60]);
cw      = addState(mot, sprintf('Release_CW\nentry:\n motor = 60;'), [1005 310 110 70]);
addDefault(mot, stopped);
addTrans(mot, stopped, cw,      'WIN',  7, 1,  [1088 235]);
addTrans(mot, cw,      stopped, 'after(0.65,sec)', 11, 9, [1002 205]);

%% Note explaining the four concepts (inside the chart, below Session)
note = Stateflow.Annotation(ch);
note.Text = sprintf(['HIERARCHY: Session > regions > Manual, FailFlash\n' ...
    'ORTHOGONALITY: Session is a parallel (AND) state\n' ...
    'CONCURRENCY: Controller, Gripper, LED, Motor run together\n' ...
    'BROADCASTING: send(IN_ZONE / WIN / LOSE / RESET)']);
note.Position = [30 700 450 70];

%% Simulink wiring: time-varying test inputs -> chart -> Scope graphs
% [time value; ...] tables; 'off' = hold each value (steps), 'on' = ramp
inputs = {
    'speak', '[0 0; 1 0; 1 1; 1.2 1; 1.2 0; 30 0]',          'off'
    'start', '[0 0; 5 0; 5 1; 5.2 1; 5.2 0; 30 0]',          'off'
    'again', '[0 0; 17 0; 17 1; 17.2 1; 17.2 0; 30 0]',      'off'
    'arrow', '[0 0; 6 0; 6 1; 9 1; 9 0; 30 0]',              'off'
    'force', '[0 0; 6 0; 9 250; 17 250; 17 0; 30 0]',        'on'
    'ai',    '[0 0; 4 0; 4 1; 4.2 1; 4.2 0; 30 0]',          'off'
};
for k = 1:size(inputs, 1)
    blk = [modelName '/' inputs{k, 1} '_in'];
    add_block('simulink/Sources/From Workspace', blk, 'VariableName', inputs{k, 2}, ...
        'Interpolate', inputs{k, 3}, 'OutputAfterFinalValue', 'Holding final value', ...
        'SampleTime', '0.05', 'Position', [30, 30 + 55*k, 110, 60 + 55*k]);
    add_line(modelName, [inputs{k, 1} '_in/1'], sprintf('%s/%d', chartName, k));
end
set_param([modelName '/' chartName], 'Position', [200 80 400 400]);

add_block('simulink/Sinks/Scope', [modelName '/Graphs'], 'NumInputPorts', '4', ...
    'Position', [520 120 570 320]);
add_line(modelName, [chartName '/1'], 'Graphs/1');    % led
add_line(modelName, [chartName '/2'], 'Graphs/2');    % servo_deg
add_line(modelName, [chartName '/3'], 'Graphs/3');    % motor
add_line(modelName, 'force_in/1',     'Graphs/4');    % grip force (input)

set_param(modelName, 'StopTime', '20', 'Solver', 'FixedStepDiscrete', 'FixedStep', '0.05');

%% Save, simulate, show
save_system(modelName);
open_system([modelName '/' chartName]);
sim(modelName);
open_system([modelName '/Graphs']);
fprintf('Saved and simulated %s.slx in %s\n', modelName, pwd);

%% ---------------- helper functions ----------------
function s = addState(parent, label, pos)
    s = Stateflow.State(parent);
    s.LabelString = label;
    s.Position = pos;
end

% Transition from src to dst. Clock positions: 0 = top, 3 = right,
% 6 = bottom, 9 = left. labelXY places the label so labels do not overlap.
function t = addTrans(parent, src, dst, label, srcClock, dstClock, labelXY)
    t = Stateflow.Transition(parent);
    t.Source = src;
    t.Destination = dst;
    t.LabelString = label;
    t.SourceOClock = srcClock;
    t.DestinationOClock = dstClock;
    lp = t.LabelPosition;
    lp(1:2) = labelXY;
    t.LabelPosition = lp;
end

% Default transition entering dst from above.
function t = addDefault(parent, dst)
    t = Stateflow.Transition(parent);
    t.Destination = dst;
    t.DestinationOClock = 0;
    p = dst.Position;
    t.SourceEndpoint = [p(1) + p(3)/2, p(2) - 25];
    t.Midpoint       = [p(1) + p(3)/2, p(2) - 12];
end

% Default transition entering dst from the left (when the space above is used).
function t = addDefaultLeft(parent, dst)
    t = Stateflow.Transition(parent);
    t.Destination = dst;
    t.DestinationOClock = 9;
    p = dst.Position;
    t.SourceEndpoint = [p(1) - 22, p(2) + p(4)/2];
    t.Midpoint       = [p(1) - 11, p(2) + p(4)/2];
end

function addData(ch, name, scope, initVal)
    d = Stateflow.Data(ch);
    d.Name = name;
    d.Scope = scope;
    d.DataType = 'double';
    if ~isempty(initVal)
        d.Props.InitialValue = initVal;
    end
end
