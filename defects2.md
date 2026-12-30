---
layout: page
title: M.A.X. 2 Defects
permalink: /defects2/
---

The article maintains a comprehensive list of game defects that are present in the original M.A.X. 2 v1.0 runtime that Interplay Entertainment Corp. sells on GOG and Steam.

Open 365 / 365 (100.00%) original M.A.X. 2 defects.

<img src="{{ site.baseurl }}/assets/images/print_label_max2.png" alt="M.A.X. 2 CD-ROM Label SPI 061 1999"> 

This is CD 12 of [Gold Games 4](https://www.mobygames.com/game/12461/gold-games-4/), a German compilation that TopWare released in 1999, and the source of the game that Interplay sells on GOG and Steam. The CD-ROM contains v1.0 of M.A.X. 2 for the English, French and German languages, without a copy protection. The CD-ROM was finalized, went gold, on 1998-06-13 14:28 (Serial SPI 061 1999). The English version is found in the MAX2 folder. The PATCH folder only contains patch v1.40 which is incompatible with the game data present on the CD-ROM so both stores sell the game without applying any of the official patches. To update this CD-ROM from v1.0 to v1.40 an interim v1.3 international patch would have been required first which was not present on the CD-ROM.

M.A.X. 2 had two distinct retail variants. The international variant was released first which went gold on 1998-06-14 00:50 (serial CD-W95-640-E). It was primarily sold in European countries and the Gold Games 4 CD-ROM is based upon it too. This variant contains game data at save file format revision 135. The other variant is the North American one which went gold on 1998-06-19 20:24 (serial CD-ICD-640-0). This one contained regenerated game data files compatible with the new save file format revision 137 that patch level v1.1 introduced. Retail patches v1.2, v1.3, v1.31 and v1.40 were only compatible with this regenerated game data. This North American release at v1.1 fixed 27 game defects, but introduced 10 new ones, and even received a completely revised audio dub for the introduction video that replaced the one Europeans received.

GOG made its release from the MAX2 folder of the TopWare CD-ROM. 200 of the 203 files are byte for byte the same. README.DOC is missing, and README.TXT has a support text of GOG in place of the sections about troubleshooting and customer service. The third file is the executable, which differs in five bytes from the one on the CD-ROM (MD5 hash: e902904bfda31d9aa7be9cd8071a3dd8), GOG hacked the executable with a hex editor to work around an issue, see defect 16.

Interplay reused the content of the GOG release for the Steam release. The README.TXT of Steam is the one of GOG with the support text cut out. Its table of contents still lists the section as `Troubleshooting & Technical SUpport`, a title that only GOG used. The Steam release even contains the library goggame-1207663783.dll of GOG and the log of a GOG setup (UNINS000.DAT), and somebody's saved game (SAVE10.DTA). The executable is the same file hacked by GOG.

There are 365 documented defects in the v1.0 game data and respective v1.0 executable sold on GOG and Steam by Interplay. The retail patches did not fix most of them and every patch introduces many new defects making things even [worse in cases](https://web.archive.org/web/19981207015911/http://members.tripod.com/%7Elenlindsay/crash.htm). By the time v1.40 got released Interplay gave up on the game and disappointed customers had no other choice but to organize a [refund campaign](https://web.archive.org/web/19990222151555/http://members.tripod.com/%7Elenlindsay/refund.htm).

| Version | Release Date | GOG/Steam version defects present | GOG/Steam defects touched, but not fixed | GOG/Steam defects fixed | Defects introduced that are not present in GOG/Steam version | All defects present |
|---|---|---|---|---|---|
| GOG/Steam | 1998-06-13 | 365 | 0 | 0 | 0 | **365** |
| v1.0 | 1998-06-14 | 362 | 0 | 3 | 3 | **365** |
| v1.1 | 1998-06-16 | 338 | 6 | 27 | 11 | **349** |
| v1.2 | 1998-07-01 | 329 | 7 | 36 | 17 | **346** |
| v1.3 | 1998-07-10 | 306 | 9 | 59 | 21 | **327** |
| v1.31 | 1998-08-04 | 280 | 9 | 85 | 25 | **305** |
| v1.40 | 1998-09-20 | 262 | 9 | 103 | 26 | **288** |

252 of the 365 defects are in every version, 100 were repaired on the way, 8 were changed
without being repaired, 2 depend on the edition, and 3 are in the game of GOG and Steam only.

The addresses referenced in this article belong to this executable, MAX2.EXE (MD5 hash: d482e4f7ac6f3b2f316607b2989fbccd), linked on June 12, 1998. They are virtual addresses, the image base is 0x400000. Campaign mission 28 is the pair of files SAVE28.CAM and DESCR28.CAM, stand-alone mission 5 is the pair SAVE5.SCE and DESCR5.SCE.

1. The game starts on Windows versions that are based on Windows NT only with the help of Windows. At the start it reads the product versions of ddraw.dll, dsound.dll and dinput.dll and accepts a file only if the second number of the version is 5 or greater (0046A92C to 0046A930), which fits the DirectX files of Windows 95 and Windows 98, for example 4.05. The same files are a part of the system on Windows NT 4.0, 2000, XP, Vista, 7, 8, 10 and 11 and carry the version number of the system, for example 5.1, 6.1 or 10.0, so none of them is accepted. The application compatibility database of Windows has an entry for a program called max2.exe that has the files max2.caf and max2.res beside it, and reports the made up version 4.7 for the three files to that program only. Under another file name, or without the two files beside it, the game does not start on Windows 11 and ends with the message `Screen Init failed.` (00490A04 to 00490A0F). The game contradicts itself, as the message of its first check reads `This program requires Windows 95 or Windows NT version 4.0 or greater.` (0040F15A to 0040F16B).

2. The game ends with the message `Screen Init failed.` if another window is the active one while it starts, although the screen works. The mouse is opened for exclusive use in the foreground (00402B6C), and it cannot be acquired while another window is active. The mouse module then reports an error (0040C1C8 to 0040C1D5), the input module gives up (00405483 to 0040548A) and the window system is not initialized (00403127 to 00403139). The caller ignores the result (00468AA0 to 00468AA5), so the next step, the creation of the first window, fails instead, and its error code is the one that the player gets to see (00468ACA to 00468AD9, 00490B16 to 00490B21). The game has a message for this case, `No mouse driver found.`, but its check comes after all of this and can never fail (00490BC0 to 00490BCB). A start from a launcher that keeps the focus, or a click elsewhere during the start, is enough.

3. Switching to another program with ALT+TAB and back breaks the picture. The video memory of a full screen DirectDraw program is lost while another program is active. When the game becomes active again it redraws the whole screen first (0040F333 to 0040F338) and marks itself as active only afterwards (0040F340), but the functions that copy to the screen do nothing while the game is not marked as active (0040DEE6 to 0040DEED), so this redraw is lost. Later calls restore the lost video memory (0040DF36 to 0040DF45, 0040E091 to 0040E0A0), which leaves it without content, and draw only the small area that they were made for. The only other full redraw is the one that Windows may ask for (0040F2AC to 0040F2EA), and it is dropped if the video memory cannot be restored yet (0040DF48 to 0040DF4A). The screen stays black or full of remains, and the picture comes back piece by piece where something moves or where the mouse pointer passes.

4. The whole game stands still while another program is active, in network games too. The function that every menu and the game itself use to read the input stays in a loop as long as the window is not active (00405638 to 00405656). The loop asks Windows for messages without waiting for one (00406CA4 to 00406CBB), so the inactive game keeps one processor core busy. The background tasks of the game, among them the processing of network packets (00490B8B to 00490B90), are started by the same function after the loop and do not run. In a network game the other computers wait for the player who has switched away, and drop the player after 30 seconds without an answer, see defect 20.

5. The functions that copy to the screen take a mutex and check afterwards whether the game is still active. If it is not, they return without releasing the mutex (0040DF01 to 0040DF08). The same happens if there is no screen surface (0040DF0E to 0040DF15). The mutex belongs to the main thread from then on. The second thread of the game, which reads the mouse and feeds the sound every 50 milliseconds (00468BD0 to 00468BEF), waits for the same mutex without a time limit (0040C760 to 0040C76A) and never runs again. An ALT+TAB during a screen update is enough. Afterwards mouse clicks and the sound depend on the main thread alone and suffer whenever it is busy, for example during the turn of a computer player.

6. The function that draws the mouse pointer with its transparent parts to the screen does not check whether the screen surface exists (0040E072 to 0040E08E), while its sister function does (0040DF0E to 0040DF15). The surface is released when the game closes the screen, and the second thread of the game may still move the pointer at that moment. The game then reads a null pointer and ends with a crash.

7. The game installs a keyboard hook that is supposed to keep the keys away from Windows (00406BB1 to 00406BC6), and it asks for a hook for all programs without naming the module that holds the hook function (004054EC to 004054F5, 00406AEB to 00406AF6). Windows 11 refuses such a call with the error 1428, and the game does not check the result. So every key reaches both the game and Windows. The F10 key, `Exit game` in README.TXT, and a tap on the ALT key, which the game uses in combinations like ALT+S, also open the menu mode of Windows, although the window has no menu. The game stands still until another key ends the menu mode.

8. ALT+F4 ends the game at once, without a question and without saving, also in the middle of a turn or a network game. The window procedure passes the key to Windows, which destroys the window, and the game calls `exit` when it is told that the window is gone (0040F28B to 0040F28D). The game's own keys and buttons ask `OK to quit to Main Menu?` first (004813D9, 0048273D).

9. The mouse pointer of the game moves one pixel for each step that the mouse reports. The game reads the raw movement of the mouse and multiplies it by a sensitivity (0040C7E2 to 0040C7F7) that is always 1.0, as no code writes to the variable and no menu offers a setting. The pointer speed and the acceleration that the player has set in Windows are not used. A mouse with 1,600 steps per inch moves the pointer over the whole width of the 640x480 screen within one centimeter, and there is no remedy inside the game.

10. The game reads the two mouse buttons by their position on the device (00402DB1 to 00402DD3) and does not ask Windows whether the player has switched the primary and secondary button. The only setting that it asks for is the size of the screen (0040D5CF). The setting for left-handed players has no effect in the game.

11. The map scrolls as fast as the computer can draw it. The game does its work in steps of 41 milliseconds (0048BACA to 0048BACD), but as long as an arrow key is held or the mouse pointer is at an edge of the map it also draws between these steps (0048BAE0 to 0048BAF1), and every drawing moves the map by a full step (0048BB49, 0048C472 to 0048C490). The function asks for the time before it draws and does not use the answer (0048BB1E). The setting `Scroll Speed` only changes the width of a step, from 4 to 64 pixels. The faster the computer, the faster the map flies by, and on a current one it is hard to stop at a certain place.

12. The setup menu has a check box for enhanced graphics, but the choice of the player does not last. Each start of the game measures the memory, decides that enhanced graphics are possible from 16,384,000 bytes on (00490B59 to 00490B65), and writes the result over the player's setting (00490B74 to 00490B7C). A player who switches enhanced graphics off finds them switched on again at the next start.

13. The game derives its installation folder from the command line that started it. The path with the file name is copied into a buffer of 100 bytes on the stack without a check of its length (004940F8 to 00494110). A longer path overwrites the return address behind the buffer and, when the folder is copied on, the path variables behind the 104 bytes that each of them has (00494326 to 00494332), so the game does not find its files or crashes. If the second character of the path is not a colon (004940E7), as in a relative path or a network path, the folder stays unknown and the current directory takes its place (00490C11 to 00490C18).

14. At the start the game checks the free space of the drive that it is installed on. It takes the first three characters of the installation folder as the drive (00490C4D to 00490C63). A network path does not begin with a drive letter, Windows cannot answer, and the game ends with the message `Error Checking Drive \!  Run SCANDISK.` although nothing is wrong (00490CF1 to 00490D2E). The free space is also calculated in 32 bits (00490C93 to 00490CA6), so a drive whose free space is just above a multiple of 4 GB is reported as almost full.

15. The program was built with the debug version of the C runtime library, which is meant for developers. No release from v1.1 on has it. Its memory manager fills new memory with the value 0xCD (00538F7B to 00538F8E) and released memory with 0xDD (0053996F to 00539986), puts guard bytes around every block (00538F47 to 00538F73) and checks them when the block is released (00539721 to 005397D2). If a guard byte was overwritten, or if something is released that is not a memory block (00539678 to 0053969B), the game stops with a message box titled `Microsoft Visual C++ Debug Library` that asks the player to abort, retry or ignore (0053E50A to 0053E551), in the middle of a full screen game. Mistakes that stay without consequences in the other releases stop or crash this one: a pointer that is read from released memory is always the invalid address 0xDDDDDDDD.

16. The test for enough memory at the start of the game is switched off by GOG's hack. The game asks Windows for the size of the memory (004909AB), but the comparison with 6,000,000 bytes that followed was overwritten in the finished executable, and the size is compared with itself instead (004909B1 to 004909B6). The answer is always that there is enough. The message `Not enough Extended Memory available to run M.A.X. 2` can never appear. With too little memory the game starts anyway and fails later, at the first request for memory that Windows refuses. The executable on the Gold Games 4 CD-ROM still has the comparison, in the same five bytes. GOG disabled the test as it misbehaved on systems with more than 2 GB RAM.

17. The start of the sound system creates a DirectSound object only to find out whether there is a sound card (00509112 to 0050913B). The object is never released (005091B9 to 005091D0), and the sound output uses a second one (00459210 to 00459239).

18. Games in a local network use the IPX protocol only. The game opens its network sockets with the IPX address family (004C7A95 to 004C7AA0), and the button `LAN Options` is disabled if there is no IPX (004AE4BB to 004AE4C4). Current versions of Windows do not contain this protocol. Windows 11 answers the request with the WinSock error 10047, address family not supported. The button stays disabled and nobody can start or join a game in a local network. TCP/IP is used only for games that the MAX2.net servers arrange, see defect 19.

19. Internet games need the MAX2.net servers, which no longer exist. The delivered MAX2.INI names the server max2.flatcat.net, and this name is not registered any more. The address that is built into the game and used if the setting is missing is 10.125.52.169 (00596BAC), an address of a private network that nobody can reach from outside. There is no way to enter the address of another player, so the advertised Internet play is not available. Of all multiplayer modes only Hot Seat, serial cable and modem games remain.

20. A computer that sends nothing for 30 seconds is removed from the network game (004BD2F7 to 004BD2FF). Switching to another program with ALT+TAB, see defect 4, is enough to lose the game.

21. A network game stands still while one player has the preference menu open. The loop of the menu reads the input and does nothing else (004E3632 to 004E3686), so the orders and reports of the other players are not processed until the menu is closed. The release notes of v1.31 name the defect as `Preference menu would pause a multiplayer game`.

22. One packet that cannot be delivered blocks everything behind it. The function that sends the waiting packets stops at the first one that the network does not accept and leaves it at the head of the queue (004E4F7F to 004E4F81). If the error does not go away, no further order or report of this player reaches the others.

23. An order or report for a unit that the receiving computer does not know yet is thrown away. The player gets the message `Unknown unit, id %i, referenced in remote packet.` and the packet is skipped (004D3B63 to 004D3B65, 004D3BE5 to 004D3C2B). It is not kept until the unit exists. The computers of the game then disagree about the orders and the position of this unit.

24. Every computer of a network game numbers the new units on its own. The packet that reports a finished unit does not contain the number of the unit (004D0450), and the receiver takes the next free number of its own count (0052C9F0 to 0052CA14). The Spawn units that hatch from an infested unit are numbered in the same way (005287F1, 0052884A). If two computers create the units of a team in a different order, later orders reach the wrong unit or none at all.

25. Orders from the network are given to a unit without a look at what the unit is doing (004D28E5 to 004D28FB, 004D2936). On the computers of the other players a shot, or the loading or unloading of a unit, that is still under way is cut short or disturbed.

26. Each move order that comes from the network is put on top of the earlier orders of the unit (004CF5CD, 004D29B0) and the earlier ones are never taken away. When the copy of the unit on another computer ends its move, it can go back to an order that its owner gave long ago.

27. The movement of a unit that belongs to another player is not checked against the borders of the map (004DB0FD to 004DB110, 004DB1EC). A step over the left or upper edge makes the game read outside of its map tables, which can crash it. The release notes of v1.40 list the crash as `Units near left edge would sometimes crash the game`.

28. The host's choice of the victory type `Capture the Flag` does not reach the settings of the players who join. The start packet of the game changes only the victory rule (004CFDDE to 004CFDED), but the function that places the flags asks the settings (00495F52 to 00495F5C). If the last game of a joining player had another victory type, the flags exist on the host's computer and not on the other one. The lists of units differ from the first turn on, and a flag game cannot be played.

29. In network games units stop firing at an enemy for the rest of the game. The attacker's computer counts each hit on a unit of another player until the answer comes back (00515057), and automatic fire skips a unit whose count is not zero (00524FE7 to 00524FEC). The owner sends no answer for a hit without damage (0051563E), for an infesting hit, for a hit by a stasis weapon (0051570F) and for a target that is in stasis already (00515719). After one such hit the attacker's units never fire at this target by themselves again, not even after saving and loading (005184CF).

30. A flag victory is declared only by the computer of the winner. The other computers never declare one for a remote team (0046FA24 to 0046FA2B), they wait for a single packet (0046FA72). If this packet is late or lost, the other players go on playing a game that is over.

31. When a player leaves the network game, the packets that still wait to be sent are thrown away (004E719F to 004E71A5). The last messages of a player who resigns or wins, the flag victory of defect 30 included, may never arrive.

32. The experience that a unit gains in a network game stays unknown to the other computers. The function that raises the values of an experienced unit ends without sending anything (0051488E to 00514893). The other computers show and use the old values of the unit.

33. Network games are saved by each computer from its own state, and the copies are never compared. When a saved game is loaded in the lobby, only a number made of the random seed and the file name is checked (004A5B4C to 004A5B97). If the computers disagreed about the positions or the hit points of units when the game was saved, they load without a message and go on out of step.

34. An automatic save that comes in while a player leaves the network game is carried out on a game that is being taken apart. The packet handler starts the save without asking whether the game is about to end (004D3C6F, 004D4902), while the end of the game has already closed the connection (0046FE1A). The saved file can be damaged or the game can crash. The release notes of v1.2 list it as a crash of the automatic save when a joiner quits at the moment the host saves.

35. Two players with the same name are the same player for the game, and the delivered MAX2.INI calls every player `Default`. The number of a player is looked up by name and the first match is taken (004D42F5, 004E54E1). When one of the two leaves, changes the team or writes a message, the game treats the other one as the author, and a ban or a whispered message for one goes to the other.

36. In the setup screen of a network game the place of a player who leaves is not freed. The label is redrawn (004E8E7D to 004E8EBD), but the number of the player stays in the place, which can block it for others.

37. A guest who already sits in a lobby can still open the fields for the game name and the password (004A5E20, 004A5E90) and send a second request to join.

38. The place of a joining player in the lobby is used before it is checked. The packet number 35 names the place, and the game writes to that place of a table (004D4319 to 004D4325) before the check, which also lets one place too many pass (004D432E to 004D4332). A damaged packet makes the game write outside of its tables.

39. The game trusts the length that a network packet gives itself. The packets 13 and 23 are copied over fixed variables with this length (004D489C to 004D48B2, 004D4A2A to 004D4A47). A damaged or forged packet overwrites the memory behind them.

40. A network packet of more than 500 bytes is written over the end of its buffer. The receiving threads ask the system for up to 512 bytes (004C6DC6, 004C7D0F), the one for serial cables for 1006 (004CA599), and copy them into a memory block of 500 bytes (004C6E29, 004C7D71, 004CA5F7). Such a packet is refused afterwards, and its block is never given back (004C685C to 004C686C). The game itself does not send packets of this size, but any other program in the network can crash the game this way.

41. Two hosts that offer a game with the same name in one network are taken for one. A computer that hears of a game looks for it by its name and its number (004B7B4F to 004B7B6A) and not by the address of the host, and every program counts its games from the same number (004BEB46, 004BEB65). A game is named after its host unless the host changes this, and the delivered MAX2.INI calls every player `Default`. The list shows one game then, and only the host who was heard first can be joined. The function that compares two addresses also calls all addresses of one kind equal (004C339E to 004C33A6).

42. Every player sees `%s has accepted the draw.` for a player who has refused the draw. The two answers to a request for a draw use the same text (004D4BDC, 004D4CCF). The line that follows says that the request was not unanimous.

43. A player who resigns in the chat menu during the first five seconds of any full hour of play gets no defeat screen. The game divides its running time by one hour and skips the defeat if the remainder is below five seconds (0045A693 to 0045A6C6). The last remaining player gets no victory screen for the same reason if the others leave at such a moment (004D0E99 to 004D0EA6).

44. After an interruption a network game in real time calculates all the time that it has missed in one go. The number of the missed steps of 41 milliseconds has no upper limit (0053431E to 00534353). After half a minute in another program more than 700 steps are calculated before the player can do anything.

45. The colors of chat lines are wrong between computers with different graphics cards. The color is sent as the raw 16 bit value of the sender's screen (004E61F4, 004D1BA7). A card with the 5-6-5 format and one with the 5-5-5 format understand different colors, and a line can become unreadable. The release notes of v1.31 list it as `Chat Color not compatible with certain video cards`.

46. Chat commands are cut after 80 characters. The game copies the line into a buffer of 80 bytes (0045A70D to 0045A71B), the text of a whispered message included (0045AD78), although the chat box of the lobby accepts 120 characters. The end of a longer message is lost. A line of 80 or more characters has no end mark in the buffer, so the game reads on into other memory.

47. Long lines in the lobby chat are cut at the right edge of the list. A message becomes one entry whatever its length (0049AC13), and the list draws only as much of it as fits (0049A8FC to 0049A92C). The rest of the message cannot be read.

48. The ENTER key in the chat menu sends an empty message to every selected player and closes the menu if nothing was typed (0045A40F, 0045A440, 0045A46C).

49. The game selects the next unit and redraws the buttons of the main screen while the chat menu is open (0048DAAA, 0048DB22). The picture under the menu changes and is drawn over parts of it.

50. A new player name that is entered in the preference menu of a running network game has no effect. The name is stored in the settings only (004E34DA to 004E34EB), the name of the team stays as it is and the other players are not told. The next time that the menu is opened, the field shows the old name again, and its `Done` button makes this one the player name, see defect 274.

51. The connection quality that a host publishes on MAX2.net is always 0 or 1. The two numbers are divided as integers and only then converted to a fraction (004E7CC8 to 004E7CD3).

52. The rating of a player on MAX2.net can be calculated in the wrong way. For the first five games an average is used, and the game takes the number of finished games of the server (004E8767 to 004E876D) and not the number in the record that it calculates with.

53. The end of a ranked game is reported to MAX2.net even if the report of its start failed (004E8631 to 004E863F, 004E8650 to 004E8671). There is also no minimum length for a ranked game, so a player can collect wins with games that last only seconds (0046FDD8 to 0046FE0A).

54. In the lobby the points in the graph of the players keep their old click areas. The list of the areas is copied onto itself and never emptied (004A4C29 to 004A4C60), and a click is compared with the oldest entries first (004A4313 to 004A4348). When the picture has changed, a click selects the wrong player.

55. In the chat room of MAX2.net the down arrow beside the list of players scrolls the list up. Both arrows call the same function (0049B710). Players below the visible part of the list cannot be reached.

56. Data for a game that the player has just left makes the network code read a null pointer (004BFE26 to 004BFE2E, 004BFE99). The error is caught, but the memory block of the packet is lost each time. The blocks come from a fixed supply, see defect 58.

57. The announcement of a server whose name is not known reads a null pointer (004B6915, 004B691D). The error is caught and the announcement is not sent.

58. The supply of memory blocks for serial and modem packets can shrink for good. If it runs out in the middle of a message, the game gives back null pointers in place of the blocks that it has already taken (004CA2C5 to 004CA2E0, 004CE975 to 004CE990). From then on messages fail earlier and earlier.

59. The setup screen for serial cables can show one port and use another. If the settings name the port COM2, the screen shows the first port of the list (0049DCB0 to 0049DCDE) while the connection uses the stored one (0049DC9F, 004E6AC0). The modem screen shows the first modem and does not store a choice at all (0049DCF8 to 0049DDB5).

60. If memory runs out while a message is sent over a serial cable or a modem, the lock of the connection is never released. The error handler continues behind the instruction that releases it (004CA4B6, 004CA4D1, 004CEB66, 004CEB6C). The game can neither send nor receive from then on and reports success.

61. A modem that is connected while the game runs breaks the list of the modems. The game takes the wrong parameter of the message from Windows, stores the number 262145 as the count of the devices (004CB329 to 004CB332), and asks for each of them the next time that the list is made (004CBEAB to 004CC100).

62. The list of the modems crashes the game if Windows refuses to describe one of the devices. The description is released (004CBF87) and read afterwards through a null pointer.

63. The check of the number of a game that a player wants to join lets every number pass that is not negative (004E5C28 to 004E5C2C). The two halves of the check are connected the wrong way. The lobby passes only numbers of lines that exist, so nothing happens in normal use.

64. Campaign mission 28, `Keep on Trucking`, can never be won. The player has to bring 8 APCs to a corner of the map. The function that counts the units in the target area stops at the first one and returns 1 (0046D8C4 to 0046D8CA), and the rule compares this number with 8 (0046EB0C). Only the defeat after the loss of the fifth APC works (0046EADD). The mission can only be skipped, and each campaign allows one skipped mission at a time (004989B6 to 004989D3). A player who has skipped another mission of this campaign cannot go on, and campaigns 3 and 4 stay locked.

65. The status screen of campaign missions 19, 27 and 49 shows the goal as reached long before the mission is won. The rule adds up what each unit costs for a single turn of its construction (0046D8AB to 0046D8B7), the status screen adds the full cost (0046D9E6 to 0046D9EA). The screen shows for example 120 of 120 while several times more units are needed, and the time of mission 19 runs out.

66. Campaign mission 49 is not won by the destruction of all enemies, although the description promises it: `Build a base worth 400 material by 150 time units or destroy all enemy units.` When a team is beaten the result is set to undecided and never to won (0046EDFC to 0046EE2E). The limit of 150 turns that the description threatens with does not exist either (0046EDE7 to 0046EDF7).

67. Campaign mission 36 is won at the end of turn 14 without doing anything. The player has to `Build a research station and run it for 15 turns.` The rule adds 15 to the turn in which a research center was finished (0046EC51 to 0046EC62), and this turn is 0 as long as there is none. A research center that is destroyed or switched off changes nothing.

68. Campaign mission 37 follows other rules than its description. The player has to destroy 80% of the enemy fleet and all transports, but apart from the transports the mission counts the fleet as beaten when less than 80% are left (0046EC70 to 0046ECA0). The player's own lost ships count as well, because the counter does not ask for the team (0046CE8D to 0046CE99). The mission is said to be lost if a single transport makes it across the Channel, but it is lost only when all transports that are left are there (0046ECA9 to 0046ECCF).

69. Campaign mission 34 is lost as soon as three of ten buildings are gone. The description says `Loss of 80% of all buildings`, but the rule counts the mission as lost when less than 80% are left (0046EBF2 to 0046EC28). The status screen divides the two numbers as integers and shows 1% for the buildings lost while all of them stand, and 0% afterwards (004737B9 to 004737CA).

70. In campaign mission 35 the player has to build 15 heavy land units and 10 air units. Any land unit counts as a heavy one, engineers and infantry too (0046CD81, 0046CD86). Units that are lost again still count, and the loss of the buildings that produce units, a defeat according to the description, is not tested (0046EC29 to 0046EC48).

71. Campaign mission 17 asks for the capture of a Sheevat mobile unit. The rule is met as soon as any enemy unit or building is disabled (0046E933 to 0046E954), a capture is not needed.

72. Campaign mission 23 asks for 4 anti-aircraft and 4 missile turrets, but two of each are enough. A finished turret is put on the list of the mission twice (0046CD24 to 0046CD6E, 0046CE3B), and the list accepts it twice (00507760). After loading a saved game the turrets count once and four of each are needed.

73. Campaign mission 23 cannot be won while a single missile or anti-aircraft turret of the player stands outside of the target area (0046EA38 to 0046EA99). Neither the description nor the status screen says so, and the mission is lost when the time runs out.

74. Campaign mission 41 forgets the 30 Spawn that it asks for when a saved game is loaded. The rule counts up for each new Spawn and down for each one that dies (0046CDBE to 0046CDD6, 0046CEB1 to 0046CEC9, 0046ED07), and loading sets this counter to 0 without counting the living ones. Thirty new Spawn are needed, and the death of an old one is still subtracted. The status screen shows the living Spawn (00473F43 to 00473F81), so it can show 30 while the mission goes on.

75. The status screens of campaign missions 39 and 41 always show 0 for `Total Animals`. The number is set to zero at the start (0046C6D6) and counted only in games that are not campaign missions (0046B89D to 0046B8E3), then the zero is printed (00473FA5).

76. Campaign mission 38 is not lost when all Concord buildings are destroyed, as the description says. The rule has no test for it (0046ECD8 to 0046ECF9), the mission goes on until the last unit is gone. Every captured command unit also lowers the number of the enemies that have to be destroyed (0046CCB0 to 0046CD0C), although command units were never counted.

77. Campaign mission 47 can be lost in a way that the description does not mention. If all enemy APCs that are left reach the squares x 65 to 75, y 25 to 40, the mission is over (0046ED68 to 0046ED85). The loss conditions name only the loss of all Sheevat units.

78. The briefing of campaign mission 32 asks the player to move `at least 50%` of the air transports to the target area. The rule wants all of them that are still alive (0046EBB8 to 0046EBE9). One transport elsewhere on the map prevents the victory.

79. Campaign mission 29 is won while the enemy's power pods still stand, although the description names them as a target. The rule counts only mining stations, engineers and constructors (0046BC56 to 0046BC9D).

80. Campaign mission 45 asks the player to destroy the enemy on `liquid-water and island-home`, but no ship has to be sunk. The rule leaves out all enemy sea units (0046BD12 to 0046BD15).

81. Campaign mission 21 is lost when the last sea transport is destroyed (0046E9C4 to 0046E9DA). The description names only the loss of all units and the death of General Larris.

82. A loaded carrier can hang the game in campaign mission 21. When it reports a certain event, the mission walks over the units inside and repeats the same request for the same unit as long as this unit is not an infiltrator (0046CF9F to 0046CFBB).

83. Several descriptions promise a victory when the enemies are destroyed or disabled, among them those of campaign missions 11, 24 and 38. A disabled unit does not change any counter of the campaign rules, it only starts a new check (0046CC81 to 0046CC95). Everything has to be destroyed.

84. In the missions that ask for the destruction of all enemy buildings only the ones that cover four squares count. Turrets, power plants, radars and storage buildings may stay. This is true for campaign missions 13, 24 and 39 (0046BAE4 to 0046BB00, 0046BB05 to 0046BB45) and for stand-alone missions 17 and 18 (0046E46C). In stand-alone missions 17, 18, 19, 20 and 22 the player loses in the same way, `All your structures are destroyed`, while small buildings are still standing.

85. The campaign rules ignore the capture of a unit, except in missions 38 and 48 (0046CCB0). A captured enemy unit still counts for the enemy, so the enemy is never beaten completely. If the captured unit is destroyed later, the count of its new owner goes down, although the unit was never added to it, and the player can lose the mission with a unit left.

86. A unit in stasis counts as destroyed in the campaign missions. It is taken off the count of its team when it is put into stasis (00514C14, 0046CEF1) and added again when it wakes up (0052858B, 0046CE50). A mission is won when the last enemies are only in stasis at the end of a turn, and lost when the last units of the player are. In campaign mission 47 the player has six stasis projectors and can win without destroying one of the 8 APCs and 2 scanners that the description names.

87. Loading a saved game changes the progress of a campaign mission. The counters and lists are cleared and rebuilt from the living units (0046C5A0). In mission 35 all units that were built are forgotten, in mission 36 the turn in which the research center was finished, in mission 49 all buildings and in missions 38 and 48 the captured unit. Mission 41 is described in defect 74. In missions 34 and 37 the 80% are calculated from what is left at this moment.

88. The time limits of the campaign missions are one turn shorter than the descriptions say. The rules are tested at the end of a turn, before the turn counter goes up (0048939D, 004893ED), and the function adds one to it as if it had (0046E774). Mission 12 asks for the listed buildings `at the end of turn 30` and looks for them at the end of turn 29 (0046E7D6). Missions 15 and 25 are lost at the end of turn 14 instead of 15 (0046E8FF, 0046EAB1), missions 19 and 23 at the end of turn 24 instead of 25 (0046EA9A). In mission 25 the time is tested before the victory, so the last enemy has to be gone at the end of turn 13. In real time the test runs during the turn as well (005349CB), and the time can be up as soon as this turn begins.

89. In real time campaign mission 12 does not end when its time is up. The rule is one of those that are tested only after a unit event (0046E733 to 0046E75B), and in real time no end of a turn takes care of it.

90. The report at the end of a campaign mission shows no lost and no captured units. The function that records them ends early in campaign games (0046D034 to 0046D052).

91. The line `Get to destination` of the mission status counts the wrong units. It compares the map square of a unit with a target area that is given in pixels (0046DA99 to 0046DAC7). Campaign mission 32 shows 0 with all transports at their destination, and mission 28 counts units wherever they are.

92. The mission status calls units that have to be disabled `Must be captured`. The line with the number of the disabled units has the wrong text (00471CE4 to 00471CF3).

93. The mission status has an empty line where the survivors and the mining stations should be. The text of the line is cleared and never filled before it is added (00471EC3, 00471F71), the two numbers go into other texts (00471F0B, 00471F4D).

94. The status of stand-alone mission 20 always shows `Remaining Buildings 0` for the player. The line is written before the buildings are counted (004751BF, 00475242).

95. The status screens of three campaign missions have lines that say nothing. Mission 37 shows `0 Built` for the Sheevat sea and air transports, because both numbers are taken from the player's team (00473AD2 to 00473B04, 00473B3F to 00473B71), and `Get to destination` counts the player's units as well (00473C22). The player cannot see how many of the 12 transports are left. The percentage of the Sheevat sea units is a division of two integers, 1% while all ships are there and 0% afterwards (00473BB5 to 00473BC6). Mission 26 shows `Units Built: 0` from a list that this mission never fills (00472FD3 to 00472FF5). Mission 39 also shows the lines `Total Spawn` and `Total Animals`, which belong to mission 41 (00473F27).

96. Stand-alone missions 1 and 2 are lost while units of the player are still alive. The description says that all units have to be destroyed, but the AWACS and the two scanners do not carry the mark that the rule asks for (0046F85D to 0046F999).

97. Stand-alone mission 4 is won while one of the two enemies is still alive. The description speaks of all land units, see defect 119, but the 24 units of the Sheevat, all of them on land, carry no mark (0046F85D to 0046F999). Only the army of the other computer player has to be destroyed.

98. Stand-alone mission 7 cannot be won after the player's infiltrator has captured a mining station or the depot of the enemy. Capturing a building does not take it off the enemy's count of the buildings to be destroyed (0046D313 to 0046D373). The count does not reach zero until the game is saved and loaded again. If the captured building is destroyed later, the count of the player goes down instead and the mission can be lost with a mining station left.

99. In stand-alone mission 8 the second way to win does not exist. The description promises a victory if the `enemy eliminated with one of each prototype intact`, but only the loading of the three prototypes onto water transports is tested (0046E58E). Destroying the whole enemy does not end the mission.

100. Stand-alone mission 11 is lost when the player's depot is destroyed (0046E0E9). The description names only the loss of the infiltrator.

101. In stand-alone mission 11 a Psi-Spawn that hatches during the game is added to the enemy's combat units (0046D0BE to 0046D0D4) and not taken off when it dies (0046D1FD to 0046D23D). The promised second way to win, the elimination of the enemy, stays closed until the game is saved and loaded.

102. Stand-alone mission 13 is lost as soon as less than two stasis projectors exist on the map (0046E1EA to 0046E20E). The description says that the heavy breeders, which could build new ones, have to be destroyed too, but the rule does not ask for them.

103. The status of stand-alone mission 14 shows a wrong number of Spawn. The line `Total Spawn` contains the Psi-Spawn units, while the rule counts only Spawn (0046E236 to 0046E297). It can show 2 of 2 without a victory.

104. Capture the Flag games do not end when a player has nothing left. The rule for this victory type looks at the flags only (0046F6BE to 0046F7A9). A player who has lost everything is not declared the loser, and the last player alive is not declared the winner without the flags.

105. In Hot Seat a Capture the Flag game that is won by holding the flags for a number of turns never ends. Each human player is tested on its own and the result of the countdown is overwritten (0046FB35). As the countdown has stopped, a new one is started (0046F76A to 0046F7A4), again and again.

106. With several players at one computer a custom scenario is not won by the loss of the units that have to be destroyed. For each player the program gathers the marks of the other teams again, and it adds the conditions for captured and for disabled units every time, whether a unit has such a mark or not (0046C29A). These two can only be met when there are marked units (0046F91E to 0046F95E), so the comparison fails (0046F98B). When the last marked unit of a computer player is gone, the game goes on.

107. The victory condition for units that have to be disabled works the wrong way round. Every unit that is disabled raises the count of the units still to be disabled, and every one that wakes up lowers it, whether it is marked or not (0046D186, 0046D195). Custom games with this condition cannot be won by it.

108. The victory condition for units that have to be captured is never tested for the player's own marked units (0046F8EC to 0046F961). A captured unit also keeps counting for its old owner in all conditions except `Must survive` (0046D313 to 0046D373).

109. A unit in stasis counts as destroyed in the marks of a custom game and in the loss statistics (0046D1A4). When it wakes up it is not added again, and if it is destroyed afterwards it is counted a second time. The count can drop below zero, and then the condition is never met.

110. When a carrier or a depot is destroyed, the units inside are not recorded as lost. The game reports the carrier once for each of them (0052FD90, 0052FE19, 0052FE9F). The numbers of the survivors, of the combat units and of the marked units stay too high, so a victory that depends on them may not come until the game is saved and loaded.

111. The number of the survivors never goes down for submarines, infiltrators and other hidden units. They are added when they are built (0046D0DB to 0046D0E8), but the function returns before the subtraction when they are destroyed (0046D1FD to 0046D221). The number of the lost units does not contain them either.

112. A team whose last unit is a Sheevat EW pod is not eliminated. Six types of units do not keep a team alive (0046F4C3 to 0046F4E6), the EW pod is not one of them although it cannot fight or build. The enemy has to find and destroy it.

113. The flags of a map count as living units in games with another victory type (0046B90F to 0046BA65). A team that has nothing left but a flag is not eliminated.

114. A game with the goal to kill all animals forgets the kills when it is loaded. The total is calculated from the living animals only (0046B62A, 0046C85F), so the status starts again with 0 killed. The victory itself belongs to the player as soon as no animal is alive, whoever has killed them (0046F83B).

115. The reports count gas clouds as built units. The only units that are left out are ground cover and similar ones (0046D018). The release notes of v1.31 list the defect.

116. The preference menu names the wrong goal in a loaded game. Loading a saved game or a scenario stores the victory type only in the rule of the game and writes the old value back into the settings (00490589 to 004905FF). The line `Game ends when` reads the settings (004E254E to 004E256B), so it shows the goal of the last game that was set up. The rule itself uses the right value. See defect 302 for the scenario editor.

117. Animals can pick up flags. The function that gives a flag to a unit asks only whether the unit moves on land (005165A1 to 005165A4). It does not ask whether the unit carries a flag already, so one unit can carry several.

118. Four plateaus of the map Adam's World cannot be reached by vehicles. WORLD14.WLD (MD5 hash: 00bd7c0b402dd165cc6bcfb90c5873ee) marks the slopes that lead to them as ground that no vehicle can enter. 205 squares of good ground, at x 77 to 92 and y 44 to 62, x 49 to 67 and y 24 to 31, x 9 to 16 and y 82 to 101, and x 8 to 16 and y 6 to 11, can be reached only by infantry, walkers and aircraft. The file of v1.1 (MD5 hash: e02fc4acf88d588485d6dc0275886ad8) shows the same picture, but has another kind of ground on 306 squares, and vehicles can drive up to all four plateaus.

119. The description of stand-alone mission 4 names another goal than the rule. DESCR4.SCE says `All land units, except scouts, are destroyed.`, but all 28 units of the computer player have to be destroyed (0046F85D to 0046F999), and 10 of them are aircraft and 8 are ships. A player who has destroyed the land units waits for the victory in vain. The text of v1.1 is `All enemy units are destroyed.`

120. Some mission descriptions contradict the mission. Stand-alone mission 3 says `All unit types are available.`, but the dock, the shipyard, the research center and the gold refinery are switched off. Mission 6 promises the `exact same amount of money and units` for both sides, but the player has 2 constructors against 1, 5 anti-aircraft turrets against 6 and 8 water platforms against 1. Mission 12 says that the enemy consists `solely` of Spawn, Psi-Spawn and incubators, but there are also 6 scouts, 6 anti-aircraft and 6 missile units, and it names `training halls`, a building that does not exist. Mission 22 tells the player to marshal the Spawn, but the player has none.

121. Two missions have different names in the menu and in their descriptions. Campaign mission 16 is called `Standard Bug Hunts` in the menu and `Bug Hunt` in its briefing, stand-alone mission 12 is called `Bug Hunt II` and `Bug Hunt`.

122. The mission descriptions contain many writing mistakes. Examples are `defensize` (DESCR12.CAM), `anlysis` (DESCR15.CAM), `recieving` (DESCR16.CAM), `causalities` for casualties (DESCR23.CAM), `recieved` (DESCR24.CAM), `that will cannot hope` (DESCR29.CAM), `severally weaken` (DESCR31.CAM), `definately` (DESCR39.CAM), `pogram` (DESCR44.CAM), `five others Commanders` (DESCR3.SCE), `hangers` and `posses` (DESCR10.SCE), `a extremely large` (DESCR12.SCE), `would like too see` (DESCR14.SCE) and `A one of one battle` (DESCR15.SCE).

123. Some units of the missions stand on ground that they cannot enter, among them a missile crawler on a blocked square and a tank on water in stand-alone mission 4, a repair unit and an infantry unit in stand-alone mission 10 and a Sheevat tank in campaign mission 18.

124. The ENTER key ends the turn of another team. In turn based games it should end the player's own turn only, but the game does not ask whose turn it is (00481312 to 0048133D). The key marks the player's team as finished and ends the turn that is running (0048D111 to 0048D142). A turn timer that runs out does the same (00481157 to 004811D9). In network games the message of this computer ends the turn of the other player on all computers.

125. The `Done` button and SHIFT with `Done` work outside of the player's turn. The first continues the stopped moves of the selected unit and its group, the second renews the attack orders of all units, and neither asks whose turn it is (00482BAC to 00482C36). The player's units move and attack in the turn of an opponent.

126. In real time games the turn number never changes. The game calculates a turn number from the elapsed time, but it uses it only for the test of the victory (005349C7 to 005349CB). The number that the player sees and that the reports, the automatic save and the computer players use is raised only at the end of a turn (004893ED), and real time has no such end.

127. The time that a game is paused counts as playing time. The function that ends a pause does not move the start time (00478A70). The duration on the last screen and in the saved games contains all pauses (0046FCA1 to 0046FCC8, 004FBED8 to 004FBEF8).

128. In games with simultaneous turns the clock stands still on its last value while the end of a turn is processed. The game changes its state without drawing the clock again (004890AF), and the function that draws it has no picture for this state (0048E0DD). It looks as if the game had stopped.

129. A game that is loaded from inside another game keeps the old game speed. The function that loads a game never sets the speed of the units again (0047A310), and only some types of saved games restore the setting of the player (004FEA0B to 004FEA7A). Movement and timers run at the wrong speed until the preference menu is opened and closed.

130. Loading a saved game gives the yellow and the magenta team the clan of the gray team in the settings. All three are read from the fourth clan of the file (004FE2BE, 004FE2DA, 004FE2F7).

131. In a custom scenario the yellow and the magenta team play with the clan of the gray team. The setup screen copies the clans out of the scenario file and uses the fourth one for the last three teams (004A1558, 004A1574, 004A1591). The advantages of the clans that the author of the scenario has chosen are lost.

132. Opening the build menu of a factory that is working and confirming it starts the current unit from the beginning. The menu gives a new build order (00457E06), and the function that starts it keeps the remaining time only for a factory that was stopped (0051E8EC to 0051E915). All turns that were spent on the unit are lost, although nothing was changed in the menu.

133. When an infiltrator captures a factory that holds a finished unit, its material consumption is given back to the old team twice. The first time is when the unit is finished (0051FF92), the second when the capture cancels the build order (0051DE30 to 0051DE56). The old team's consumption is shown too low until the numbers are calculated again.

134. A building for which only better shields are available is not offered for an upgrade. The test compares the hit points, the attack and the other values, but leaves out the shields (0051E319 to 0051E323). The player has researched the shields and cannot use them for standing buildings unless something else has improved as well.

135. An upgrade that reaches a unit while it is disabled does not raise its armor. When the unit wakes up, the other values are brought up to date (005284CC), but the function does not write the armor (0051BE90). The unit keeps its old armor, although its display shows the new base value.

136. The list of the custom upgrades uses the values of the red team for its order and for the filter of the combat units, whoever is upgrading (0045F18D, 0045F280, 0045F293). A player whose clan changes the values of a unit sees it in the wrong place or not at all.

137. In the purchase screen the `Buy` button is lit after a sale although the gold is not enough. The test compares the price of the unit that was just sold with the gold that was given back for it (00461171 to 004611B7), so it always succeeds.

138. Starting a game on a map without a piece of land of 4 by 4 squares never ends. The search for the first mineral deposit of a team goes round its starting position in growing rings, and nothing limits their size (00494DB7). The map English Channel consists only of water and has no such place. A custom game on it hangs before the first picture. The planet menu does not offer the map, but a game can start on it nevertheless, see defect 139.

139. A custom game can start on another planet than the one that the planet menu shows. The menu offers 27 planets, and London, Berlin, Paris and Los Angeles as well once the player has reached the fourth campaign (004ACB40 to 004ACB5D). It looks for the planet of the last game among them, and if it is not there, it shows the first one, Adam's World (004ACB65 to 004ACB87), but remembers the number of the last planet (004ACB1C). If the player confirms without choosing a planet, this number is used for the new game (004AD878 to 004AD885). After campaign missions 34, 35, 36 and 38 the game starts on one of the hidden Earth maps. After mission 37 it starts on the English Channel and hangs, see defect 138.

140. The game crashes if the player creates a network game after one of the campaign missions 34 to 38. Every game stores its planet in the settings (004FA200 to 004FA204), and these missions take place on planets that are hidden from the menus. The function that returns the name of a planet knows only the planets that are offered at the moment and returns an empty pointer for all others (004AC8A6 to 004AC8EA). The screen in which the host sets up the game copies the name without a test (004A3083 to 004A3093). The settings file is written after every finished campaign mission (00499037), so the crash comes back after a restart until another planet has been played.

141. Single animals are placed one square to the right of and one below the square that was tested. The search has already moved on when the animal is created (00495662 to 00495687, 00495698, 0049589C to 004958AD). An animal can stand on water, on a rock, on another unit or beyond the edge of the map.

142. Units that are destroyed on certain ground leave no rubble. The test wants plain land and does not know the ground type 10h (00411B21, 00411B3C, 00411B4B, 00411B6E), which exists on 29 of the 32 maps. There is nothing to salvage from such a unit.

143. In a new game the team whose units react first depends on the game that was played before. The first team is chosen (0052CE53 to 0052CE8A) before the types of the players of the new game are set (00480202 to 00480232).

144. The countdown for the last players of a turn does not run if the turn itself has no time limit. In games with simultaneous turns the clock is set to the time that the others still have when one player ends the turn (0048D171 to 0048D1C7). The clock was stopped at the start of the turn (0048E1BF), and nothing starts it again (0048E1B0 to 0048E1CD). It shows the time and stands still, so one player can keep all others waiting for as long as they like. v1.3 starts the clock.

145. The `<` and `>` keys can hang the game. They walk over the list of the units until they come back to the selected one or find the next one (004108D3 to 004109D5). If no unit is selected and none of the player's units can be selected this way, for example because only buildings are left or all units have used up their movement, the walk never ends (0048C2CA). The function that updates the buttons makes the same call (0047A04B). The release notes of v1.31 list the lockup.

146. The game crashes if the player types a name for a unit and the unit is destroyed in the meantime. The destruction clears the selected unit (0052F3FE to 0052F425) and leaves the text field on the screen. The ENTER key then gives the name to a unit that does not exist (0047E658, 0047E663, 0051C895).

147. The game can crash when a unit that is repairing another one loses its partner. The repair reads the partner through a pointer that may be empty (0051CE97, 0051CEA2). The release notes of v1.2 list it as `Repair Unit Crash`.

148. The game crashes when a unit that is just entering a depot, a hangar, a dock or a transport loses it. At the end of the shrinking the game notices that the container is missing (00530AA1), sends the unit away and then reads the missing container all the same (00530AFF to 00530B03). It happens to a stolen unit that goes back to its own team at this moment because the infiltrator was destroyed (0052F4E7, 00524122 to 00524129). In a network game the packet about the event crashes first (004D206D).

149. A unit that is entering a container while the container is destroyed disappears without being destroyed. The search for a container does not look at the hit points (00413F96 to 00413F9F), and the unit is loaded into the wreck (00530ACE to 00530AD0). It stays in the lists of its team, cannot be unloaded and is not counted as lost, so a beaten team can stay in the game because of it.

150. The game crashes when an infiltrator captures an engineer or a constructor that is just putting up the tape for a building. The new team finishes the preparation (00533AB8 to 00533AC4), but the tape is looked up by team and does not exist for the new one (0051E47F, 005201F6).

151. Units on patrol drive past enemies without firing. Automatic fire is allowed for a moving unit only in the state in which it stands still (00528FFE to 00529005), and patrols are no exception. The release notes of v1.2 list the defect.

152. A unit that breaks off an attack forgets where it was going. The end of the pursuit removes its path, its waypoints and all of its earlier move orders (005312BF to 005312C4, 00531E74 to 00531EB1). A patrol ends after the first enemy.

153. A unit on a route with several waypoints turns back to the first one. Whenever its path is calculated again, a waypoint is added or the movement goes on after a stop, the route starts at waypoint 1 (004DECB6 to 004DECD2, 00531826 to 00531834, 0041463B to 00414649). The unit drives in circles and loses its turns. The release notes of v1.31 mention units with waypoints in turn based and multiplayer games.

154. In turn based games a unit that is ordered to attack a target out of range only plans its way when the first path does not lead to the target. The new order starts in the state that is used for planning waypoints (0053136D, 00531387 to 0053138D) and not in the one that moves the unit, so the unit stays where it is. Units of the computer and of the wildlife are affected as well.

155. In turn based games an engineer that builds a road or connectors along a path stops for good when it runs out of movement on a square where it cannot build. The build order stays in the state of a moving unit (004DB0DC to 004DB0E5), which only plays the animation (00532223 to 005322A8). It needs a new order from the player.

156. The popup keys give orders to units that cannot be given orders. A click refuses a unit that is disabled, in stasis or inside another one (00483195 to 004831B0), the keys do not ask (0047E013, 0047E088). The player can send a disabled unit.

157. The blast of a mine hits a unit from the wrong side. The opposite direction is calculated with a division by 7 in place of 8 (00531DC9 to 00531DD8). A unit that moves in direction 3 is hit from direction 0 and not from 7, so the effect is drawn on the wrong side.

158. A unit can take the damage of one mine more than once. The test for a mine under the unit does not ask whether the mine is already exploding (00531DBA), and the damage is done again (00531E28) if the unit is ready for new orders before the explosion is over.

159. Weapons with a blast radius hit a large building up to four times. A building stands in the list of each of its four squares, and the list that should remember the units that were already hit is asked (0051AF95) and never filled. Large buildings take a multiple of the damage that the weapon has.

160. Weapons with a blast radius do too little damage to a building that lies to the left of or above the impact. The distance is measured to the upper left square of the building and not to the nearest one (0051AFE9), so a building that touches the impact with its right or lower side is treated as farther away.

161. A blast hits the finished unit that waits inside a factory. The function does not ask whether a unit is on the map (0051AF32 to 0051AF4A), while a normal shot does (004130F7). A unit can be destroyed in its factory before it ever comes out.

162. A unit that is picked up while a shot flies towards it is hit inside of the transport. The shot keeps its target (0051ABE0) and does not ask where the target is, and the pick up does not ask for a shot (005334B4 to 005334D7).

163. An air transport takes its passenger wherever the passenger is. The unit is shrunk when the transport starts to come down (0053343E to 00533444) and can still take orders. At touchdown only its hit points and a few orders are tested (005334B4 to 005334DE), not its position. A unit that has moved away in the meantime is taken from its new place, a unit that has started to build is taken in the middle of its work.

164. A unit that cannot be taken at the touchdown of an air transport stays tiny. It was shrunk when the transport came down (00533852 to 00533861), and a unit that is firing or is hit at this moment is left behind (005334B4 to 005334DE) without getting its size back (0053360E to 00533619). At most zoom levels it cannot be seen any more. The player gets the message that it was loaded (00533714).

165. An infiltrator steals or disables a target that is not there any more. When the attempt is decided, the game asks only for the team and whether the target is already disabled (00527368, 005273C2 to 005273CF). A target that has moved away, has gone aboard a transport or was destroyed during the approach is still taken over or disabled.

166. A disabled transport can be stolen with units aboard. The rule that should prevent it asks whether the infiltrator carries something and not whether the transport does (004859B6 to 004859C9). The passengers stay units of their old team inside a vehicle of the new one.

167. A missile that is in the air when its launcher is stolen does its damage for the new owner. The impact asks the launcher for its team (005158EF to 00515923). It can hit the units of the player who fired it. A launcher that is destroyed can still gain experience from the hit.

168. An engineer or constructor can be stolen while it still stands on a building that it has just finished. The building stays closed until its new owner moves it away (00533C1F to 00533CC7), and if the team of the building fires at the engineer, the building is destroyed with it.

169. Units with a stasis weapon keep firing at an enemy that is already in stasis. Automatic fire refuses such a target only for other weapons (005290F0 to 0052910A). The shots are wasted while other enemies come closer.

170. Units that infest their victims keep firing at a unit that is already infested. Automatic fire does not ask for the infestation (00528F10), and the hit has no effect (0051567D to 0051568B).

171. Units that fire at will take the first target in range (005250B8 to 005250C2) and do not prefer the ones that can shoot back. They waste their shots on unarmed units while they are being hit.

172. A unit that wakes up from stasis or from being disabled draws no fire from the enemies around it and does not go on with an automatic repair. The timer ends without telling anybody (005284C1, 0052860D). A repair unit stays idle until the player notices.

173. A disabled unit that is destroyed stays on the map until the time of the disabling is over. The explosion of a unit is an order like any other, and a disabled unit does not carry out orders (00533ABF to 00533AC9, 005155BC). It blocks its square and can be mistaken for a unit that still works.

174. In games with simultaneous moves a unit that is disabled at the very moment when it wanted to fire keeps its shot. The order is given without asking whether the unit is disabled (00534A38 to 00534A4B, 005315E9 to 005315EF). It fires when the effect ends, several turns later.

175. Knibs never attack power generators, power pods and EW pods. These three do not have the mark for a target of the Knibs (0052A005, 0052B139, 0052B18A, 004308C3 to 004308C8), so they can stand next to a nest without danger. The release notes of v1.40 list it as `Knibs would not attack power generators`.

176. The Sheevat incubator can attack living units that fly. For an incubator the test of the target returns only whether the target is organic and does not ask whether it is in the air (00413289 to 0041329E).

177. A raised bridge that is destroyed can stay on the map as a ghost. A destroyed bridge is taken out of the list of the ground cover only (005305FD to 0053060B), while a raised one stands in other lists too. It can still be drawn and still block ships.

178. A bridge that is down can close its square to ships. The path finding treats every bridge in the list of the standing units as an obstacle and does not ask whether it is raised (004DFF1C). The release notes of v1.40 mention bridges that are stuck in the up position.

179. A bridge is raised for units that could drive over it. The test for a ship under the bridge accepts units that move on land and on water (00530D1E to 00530D22).

180. A submarine or an infiltrator that uses its last movement to make way for another unit is discovered while it moves. The unit that wants to pass asks again during the step, and a unit without movement left is refused (00524506 to 00524529) before the test whether it is already moving (0052454F to 00524565).

181. Two hidden units of different teams can block each other for ever. A unit that is asked to make way looks for a free square with the eyes of its own team (005245E2 to 005245E8) and can choose the one of the unit that has asked. The step is refused because the square is taken (004DB233), and both ask each other again and again. The turn does not end meanwhile.

182. A unit that makes way for another one can forget its own order. If it is waiting for its path to be calculated, the order is removed (005249BB to 00524A00, 00524A2C to 00524A31) and the side step takes its place. The unit takes one step and stays there.

183. A unit of a computer player, or of another player in Hot Seat, does not stop at once when it sees an enemy. The stop is only noted (00492070, 004920EF) and carried out later (005348DE to 0053492B), but a unit that nobody watches makes all of its steps in one go (005171A9 to 005171FF, 004D9E78). It stops several squares too late or not at all.

184. Aircraft fly on into the fire of enemy escorts although `Pause When Enemy Sighted` is on. For this pause the game has its own table of what an enemy can shoot at (004921B8). The escorts of both sides stand in it as units that attack land units and ships (00491DFC), although they can hit only aircraft (0041210B). Land units and ships stop for an escort that cannot harm them. Aircraft stop for a Sheevat ground attack plane (00491DEE), which cannot shoot at them.

185. In real time a repair goes on after an interruption wherever its target is. The repair asks only whether the target is alive and not in stasis (0051CF09 to 0051CF1B), not whether it is still beside the repair unit or of the same team. A repair unit that wakes up from being disabled repairs a unit at the other end of the map, and a unit that was captured during its repair is repaired for the enemy.

186. The members of a group do not stay together. The speed of the group is stored in its leader and only lowered when a unit joins (005174A6 to 005174B2), the other members keep their own numbers.

187. An air unit in a group can fly much farther than it should. A member of a group flies on as long as the group has speed left, even if its own movement is used up (004D9678 to 004D9688). The movement points are then lowered below zero (004D937A to 004D937C) and become 255.

188. A unit that is loaded into a transport or a hangar stays a member of its group. Nothing removes it from the list (0053352C to 00533545).

189. A Sheevat EW pod that steals or disables a unit can stay invisible, although it stands in the detection range of its victim. The action updates only what the teams know about each other (0052744E) and does not make a new test of the detection.

190. The builders of other teams remove the marks of the player's planned buildings. A mark is looked up by its square only and not by its team (0051DB1F to 0051DB29). If an enemy wants to build on the same square, the player's plan disappears from the map.

191. The squares of a finished building look free to other teams as long as its builder still stands on them. The building is not on the map yet (00520470), so other teams do not see it (0051BBC6), but it already blocks (004DB21C to 004DB22F). Enemy units plan their way through the building again and again.

192. A unit that is disabled or destroyed in the middle of a diagonal step can stay listed on the wrong square. The mark that it stands on two squares is cleared at the first of the two borders (00516ACB), and the clean up at the end relies on it (0051B473 to 0051B47B). An empty square can stay blocked, or the unit cannot be selected where it stands.

193. A unit whose sabotage is interrupted stands a pixel or two beside the middle of its square. The infiltrator's work shakes the unit, and the movements add up to nothing only after a full round (00522B0D to 00522B7D). If the infiltrator is destroyed, nobody finishes the round.

194. In very long games units get numbers that are still in use. The numbers of a team start again at 1 after 8,190 new objects (0052C9F0 to 0052CA14) without a test whether the old owner still exists. Orders and reports can then reach the wrong unit.

195. A pile of rubble that is left in the state of being destroyed stops a turn based game. Every object in this state counts as a running attack (005339C5 to 005339D5), and as long as an attack runs the game tests neither the time limit nor the end of the turn, and the computer players do nothing (0048BEB7 to 0048BEF6). v1.40 takes such piles out of this state. How they get into it is not known.

196. The computer never orders units that defend its base against aircraft. To share out the air strength of its enemy it looks for its own buildings in the list of the mobile units (0041A4BB, 0041A60A), where no building ever is, and leaves the calculation with zero (0041A7B5). Fighters, mobile anti-aircraft units and escorts for the defense are not asked for.

197. The computer never builds a defense against Infiltrators and Psi-Spawn. It adds up their value (0041A8AB to 0041A8E7, 0041A913), but the list of the units that help against them is empty (0041977D to 0041979C), while the lists for the other seven kinds of attackers are filled in the beginning (00419990).

198. The computer never searches for mines. It prepares a search when one of its units runs onto a mine or sees one (00447E83, 004480A0) or when it suspects one (00442C08), but the function that has to ask for a surveyor is empty (0042ED83, 00513360), and a unit without work is refused as well (004334C7, 00431510).

199. The computer builds anti-aircraft units to fight infantry and sea transports. Its lists of the units that help against these two contain the Mobile Anti-Aircraft of both sides (00446B29, 00446BFB, 00446EA4, 00446F76), which can hit only aircraft (0041210B). They take part in attacks in which they cannot fire.

200. The defenses of the computer can face the wrong enemy. Once in every turn it chooses the enemy unit against which a new gun is placed. A mining station is meant to come before everything else, but the test for it has no effect (00441889 to 0044188C, 004418B8 to 004418C7), so any nearer unit, for example a scout, takes its place.

201. The factories of the computer never build at double speed. The amount of material that decides about it is read from a variable that is always zero (0042C7AF to 0042C86C).

202. The computer plans mines right beside its own buildings. The two loops that have to take the squares around its buildings and guns out of the plan run only as long as a coordinate is below zero (00443677 to 0044367A, 0044379B to 0044379E), which it never is.

203. A mine layer of the computer is sent to a square that it cannot reach, turn after turn. The nearest planned square is chosen without asking for a way (0041B43E to 0041B4D8), a failed move is not reported back (0042D4D4 to 0042D4DF), and nobody takes the square out of the plan. The mine layer lays no mines any more.

204. A sea mine under a bridge can stop a building of the computer. If the mine lies on the site, a mine layer is asked for that fits the ground, and a square with a bridge counts as land (0042D92E to 0042D940, 0041193C to 004119C3). The land unit cannot lift a sea mine (0052255E to 00522568), so it stands on the bridge and tries again and again.

205. The computer plans buildings across the access to other planned buildings. The loop that keeps the squares around the planned ones free begins with the empty end of the list, which the loop before it has left behind (0042760E to 00427619, 004278E1 to 004278EC), so it never runs.

206. The computer walls in its own builders. Buildings of other teams count as free squares when it chooses a site (004271C8 to 004271D8, 00428499 to 004284A0, 0042738B). A site beside a derelict can have a single way out that the computer closes later with the next building.

207. A computer that plays the Sheevat closes the exits of its factories. The last free square beside a factory is kept free only for the depot, the dock, the two plants for land units and the shipyard of the humans (00427867 to 0042787E), not for the hive, the sea pen and the breeders. The units inside cannot come out.

208. A computer that plays the Sheevat often builds no ships. A shipyard may stand up to ten squares away from the other buildings, everything else only up to four (00428830 to 0042883D), and the sea breeder is not named beside the shipyard. If the water is farther away from the base, the computer finds no site for it.

209. The computer wants to build on the bridges of other teams. Only its own bridges are marked as occupied (0042774C to 00427806). The builder drives there, the construction is refused (004237DB to 004237EC, 0040F8F3 to 0040F932), and the next search offers the same square again.

210. A builder of the computer that finds no way to its site gets the same site again. The choice of a site does not ask whether the builder can reach it (00425A3C to 00425A9F, 0042353D to 0042354E, 0042526F). Every try takes a bulldozer away from other work and gives a factory a new order, and the turn of the computer does not end meanwhile.

211. A building of the computer stays unfinished for ever if its builder is destroyed during the construction. A new builder is asked for only before the construction has begun (0042350D to 00423523). The site stays reserved, and the computer counts the building as one that is being built.

212. A builder of the computer that is disabled on its finished building never leaves it. The disabling removes its task (00527824), and a unit in this state gets no new one (00431559 to 00431575). The building stays closed until a saved game is loaded, and it is destroyed together with the builder (00533C4F to 00533C8B).

213. A constructor of the computer can begin its building in the middle of a step. The task that sends it off the site takes the movement as finished without a look at the unit (004354DC to 004354E9), and the building order is given without a test (00423A67). The square that the unit was moving to stays blocked for others as long as it builds.

214. The computer cancels the bridges to its buildings on the shore. A bridge that belongs to a building is given up as soon as the construction of the building begins (00423200 to 0042320F, 00423310 to 00423331). Land units cannot reach the building.

215. The computer orders bridges on squares with a water platform. On its map of the crossings bridges count as land, but water platforms do not (00424392 to 00424397, 0042444D to 00424452). The order finds its square occupied and is given up or carried out somewhere else.

216. The computer passes over targets that its land units could reach from a platform or a bridge. Its map of the distances to land leaves out the bridges and platforms of the Sheevat (0044E6D6, 0044E6DB, 004358E0, 004358E8) and every platform that is built during the game (0043578D). A target that is farther away from the known land than the range of the unit is not attacked (0041674D, 0041676C).

217. The computer builds bridges that lead nowhere. If the square of a planned bridge is blocked, the bridge is moved to another water square of the base. Only water platforms are excluded from this (00425257 to 0042526F).

218. A bulldozer of the computer that stands on a large pile of rubble cannot clear it. It counts itself as an obstacle on the square (00411D49 to 00411D67, 0042D5AC to 0042D5B5) and gives the work up, although it has just arrived.

219. A bulldozer of the computer is sent to the same rubble again and again. The danger is tested for the square of a small pile (0042E237 to 0042E249), but the bulldozer has to clear the large pile that lies over it (00411D8D) and finds that place too dangerous (0042D5BB to 0042D5DF, 0042D72F). It goes on like this until the time of the computer players is used up, in every step of the game.

220. Rubble under enemy fire on a building site keeps the factories of the computer busy. The building asks for a bulldozer without a look at the danger (00423EF8 to 00423FF0), and the bulldozer refuses the work (0042D5BB to 0042D5DF). It is asked for again in the same turn, takes units from their work and lets factories begin and stop bulldozers.

221. A road that is being built on a building site keeps the computer busy until it is finished. The site cannot be cleared while the engineer works (00434BE4 to 00434BE9), the search for another site gives the same one (00425929 to 0042592F, 0042526F), and it has to be cleared again. This is repeated until the time of the computer players is used up, in every step of the game.

222. The computer wastes its time after every finished building. From the moment in which the builder has left the site until the building is ready, the builder is told again and again to leave it (0042580D to 0042585C, 004232A5, 0043D1CC), until the time of the computer players in this step of the game is used up.

223. A factory of the computer that was disabled during its work can keep a finished unit inside for ever. The disabling removes the task that has to let the unit out (00527824). If the factory gets a new task, it starts the next unit without asking whether one is waiting (0042C790, 0051EFE0), and only the second one is let out (005200F5, 0042CB23 to 0042CB67).

224. A factory of the computer with an empty list of orders can stay idle for the rest of the game. A factory with a building order is handed to a task without a look at its list (00428AB4 to 00428AC2), and the first entry is read without a test (0051DACC).

225. Two factories of the computer put their new units on the same square. The square is chosen while the first unit is still inside (0043D2F0). When the units come out, only hidden units, submarines and transports are looked for on it (0052F7BD, 004DAE33 to 004DAE55).

226. The computer counts defenders that it never got. An ordered unit is taken off the list only if the group that has ordered it receives it (0041A2F8 to 0041A2FF). If another group gets it, it stays on the list for the rest of the game (004197AE to 004197E0), and fewer defenders are ordered from then on.

227. A builder of another team keeps the computer from using its own builders. The search for the nearest one does not ask for the team if the unit is building (00433D83 to 00433DF8). If it finds one near the site, it takes nobody (00433E77 to 00433E7F), and the work waits.

228. The computer gives up a unit that finds no square from which it can fire and takes it back at once. This is repeated until the time of the computer players is used up, in every step of the game (0041F87F to 0041F890, 00418DFD, 0041837D, 0043341A). If its own units stand on all squares around a derelict, nobody sends them away and the infiltrators never get to it.

229. The game can crash when the computer merges two attacks. The attack that has handed over its target still waits for the units that it has asked for (00420C00 to 00420C0F). If a scout arrives after the target was destroyed, the position of the missing target is read (0041D401, 0041CD50 to 0041CD59).

230. An attack of the computer without a scout is led by the wrong unit. The unit nearest to the target has to lead, but the distances are compared only if there is a scout (0041EF74 to 0041EF89), so the last unit of the list is taken. A whole attack can wait for one slow unit that stands in its own base.

231. The computer misjudges the strength of its attacks. The damage that a unit can do is added when it joins (0041803A), and a newly calculated one is taken off when it leaves (00418DB4 to 00418DC4), after the target or the unit has changed. Attacks start too weak or wait for units that are not needed.

232. A finished attack stays with the unit that has led it. Other ways to end an attack release the leader (0041B777, 0041CC7F, 0041F198), the one for a destroyed target does not (0041C310). The finished attack is called again whenever the unit moves, fires or is hit.

233. An attack of the computer asks for a scout and refuses the one that comes. The nearest unit of the right type is chosen without a look at how far it sees (00433DFA to 00433E41), and the attack sends it away if this is not enough (0041D412 to 0041D43B, 0041D4B1). Two attacks can take the same units from each other until the time of the computer players is used up.

234. Two scouts of one attack change places without end. If neither can come closer to its target, the targets are exchanged (0041D504 to 0041D559), the other scout is now the nearer one and takes over (0041CBAA to 0041CBD7, 0041CCB0 to 0041CCC3), and everything begins again. The computer players lose their time, and the attack makes no progress.

235. The computer takes its damaged scouts out of the repair. A scout for an attack is chosen by team, type and range only (0041C996 to 0041C9DB). If it has a quarter of its hit points or less, the attack sends it to the repair at once (0041C89D to 0041C8A0). It goes to and fro and is neither repaired nor used.

236. The computer chooses scouts that cannot move. A scout that is still in its factory, aboard a transport or disabled passes the test (0041C996 to 0041CA53), and the attack waits for it.

237. The computer runs out of squares from which it can fire. Squares that it had cleared get a mark that keeps other units away. The mark is removed only as long as the cleared area is in the list (00434A0A, 00434A86), and the area leaves the list first (00434C70, 00434C86). The attacks skip marked squares for the rest of the game (00421E88), until a saved game is loaded (0044AF0D).

238. The computer keeps the way free for moves that have ended. When a move ends, is canceled or loses its unit, the area that it has asked for stays in the list (00437C57, 004374C6, 0043A473, 004384B6). In a crowded base the areas pile up, units are sent away without a reason, and the turns of the computer take longer the longer the game lasts.

239. Units of the computer that hit a whole area do not fire at a target out of their range. The computer orders a shot at a square near the target (00415B03 to 00415B15, 00415B87), but the distance is measured to the target itself (005311D9) and the order is dropped (00531266 to 005312CC).

240. Units that the computer sends to support an attack get the same square. The choice does not look at the squares that other units are already heading for (00417795 to 004177B7, 0041784E). Only one of them can stand on it.

241. Units of the computer that are sent home or set down by a transport get the same square. The choice looks at the units that stand on a square (0043E5C4 to 0043E5D5, 0043753A, 004375D6) and not at those that are on their way to it. The second one has to wait beside it.

242. A unit of the computer that has once found no better place for its retreat does not retreat any more. A mark is set (0043CC3A) that forbids further retreats (00431728), and only a new order to move removes it (004393EA, 0043A3A3). The unit stays under fire.

243. Units of the computer give up their way for a danger that does not exist. In games with turns a unit is fired at only where its move ends (0051B521 to 0051B526), but the computer tests every square of the way (004396F9 to 00439721, 00439780). The unit stays where it is, although it could cross the dangerous squares in one turn.

244. Units of the computer follow the way of another unit from its beginning and not from the point nearest to them (00448CFC to 00448D06). A transport can pick up a unit and set it down on the same square again and again, and the turn of the computer does not end meanwhile.

245. Units of the computer drive past their destination. The way of another unit is used if it leads near the destination (00448C23 to 00448C6C), but it is followed to its last square (00437D37 to 00437D61), where the move counts as done (00438DF1 to 00438DFB).

246. Units of the computer plan only two thirds of the way that they can cover in a turn. A straight step is charged like a diagonal one when the way is put together (004DD818 to 004DD830). The rest needs another search.

247. A search of the computer for a destination can go on for ever. It checks squares in growing rings around its unit, but it may have handed the work to another unit in the meantime (0042F876) and then measures from there (0042F34D to 0042F361, 0042F3F5 to 0042F40B). The rings never close, and the turn of the computer does not end.

248. Sea transports of the computer drive to the upper left corner of the map. The place where they pick up a unit comes from the plan of the unit (0043C084 to 0043C190) and is set to -1 if no transport was planned (00437461). Nobody tests it.

249. Two transports of the computer serve the same passenger. A transport without work takes over a unit that is waiting without asking whether another one is already on its way (0043B711 to 0043B714).

250. The factories of the computer build transports for units that do not need them any more. A unit whose move ends before it is picked up keeps its seat (00437C48 to 00437C52, 0043B14F to 0043B17B), and the transport stays ordered as long as one seat is taken (0043AEF0 to 0043AEFC).

251. The game can crash when a loaded transport of the computer finds its way blocked. It looks for a place to set down its passenger and does not test whether it still has one (0043C3C5 to 0043C3D8).

252. A transport of the computer that unloads at the east or the south edge of the map reads beyond the end of the map data (0043A956, 0043A9BC, 0043A9D3, 004E15CD to 004E15D8). The square is accepted or refused by chance, or the game crashes.

253. Land units of the computer wait for their ship on a bridge. A bridge counts as land (00438709), so the ship is sent there (0043C084, 0043C190), but it cannot pass a bridge on which a unit stands. Both wait for each other.

254. A unit of the computer that was set down by a transport does not know where it stands. The old part of its way is kept (0043BFBA, 0043FB4A) and nobody compares its square with the destination (00438DDC, 00438DF1 to 00438E0D). It reports that it is blocked, although it has arrived, or it walks back to the place where it was picked up.

255. Units of the computer walk on without movement points. A transport takes a unit that has used up its movement, gives it two points for going aboard (0043F4AA to 0043F4B1) and sets it down at once if its destination is close (0043F9C1, 0043FA2E to 0043FA42). The unit makes a step and is picked up again, for the rest of the turn.

256. An air transport of the computer sets down its passenger on another unit. The square is tested only before the transport comes down (00532B68) and not when the passenger gets out (00532C7B to 00532CA0). If a unit has driven under the transport meanwhile, two units stand on one square.

257. The computer unloads destroyed units. Nobody asks whether the passenger has hit points left when it is put on the map (00532C87 to 00532C9D). It stands there as an active unit without hit points. The release notes of v1.40 list the defect.

258. An aircraft of the computer that waits for another one uses up the time of all computer players. It asks for another try in the same step of the game (00439301 to 00439311, 0043941F to 0043944F), but the other aircraft moves only in the next one.

259. The computer sends aircraft onto a square that another aircraft holds. The number of the step is compared after it was changed (0043928E, 0043932C to 00439335, 004393AF to 004393C3). Two aircraft end up on one square, or the move is given up although another square is free.

260. A damaged unit of the computer and a repair unit that cannot reach each other use up the time of the computer players. The meeting is called off (00450465 to 00450496) and arranged again at the same moment (0044FC99 to 0044FCA9, 0044FE28 to 0044FE90).

261. Units of the computer drive to meetings that were called off. Only the appointment is taken off the other unit, not its order to move (0043DE97 to 0043DEB0, 0043D7B9 to 0043D7D2).

262. A builder that finds no way out of a large building site stays in a corner of it. The failed step does not bring it back to the middle (0051B5B7 to 0051B5F6, 00532664 to 0053266A), and from there it is sent to squares on the other side that it cannot reach (0043D48E, 0043D66A). The turn of a computer player may not end.

263. Hidden EW pods of a computer player make way for enemy units. The test for making way does not exclude buildings, and a unit without movement is refused only for human players (005244F0 to 005244FD, 0052450B to 00524529, 005247D1). The building moves to another square.

264. Units of the computer gain movement points by making way. The points for the step are given back before it is made (00524691 to 005246A9), and a step that fails takes nothing back.

265. Infiltrators of the computer can disable and steal submarines, the player's cannot. The computer has a rule of its own for submarines and similar targets (004164D5 to 00416530), while the player's orders are limited to nine types of units (004132C4 to 004132F3).

266. The computer repairs disabled units, the player cannot. The player's click is refused (00486098 to 004860CB), the tasks of the computer do not ask (00450149 to 00450176, 0051CA17).

267. The computer judges by chance whether a square lies under the fire of the wildlife. It notes for six teams whether their units are visible, but the wildlife is the seventh team, for which the value was never set (00436971 to 00436A43, 00436AEE to 00436AF7).

268. The computer misjudges the danger for its Spawn. The visibility of all squares of an area is read from the first column of the area (005111F4, 005113F1), so squares that were never seen count as seen and the other way round.

269. A lowered bridge is processed and drawn several times after a computer player has used it. Every land unit of the computer that drives onto it adds it to the list once more (00530D6E). When the bridge is destroyed, only one of the entries is removed (00530605), and a bridge without hit points stays behind.

270. The turns of the computer take longer on maps without water. The search for the nearest water finds nothing, and this result is stored like a missing one (0044E85A to 0044E86D, 0044E979 to 0044E981), so the whole map is searched again for every question. Ten of the 32 maps have no water: WORLD6.WLD to WORLD12.WLD, WORLD20.WLD, WORLD23.WLD and WORLD25.WLD.

271. The `A` key crashes the game if the selected unit is an infiltrator that has not reached the end of its route. In games with turns such a unit has 17 keys (0052E280 to 0052E2F3, 0052D078 to 0052D23B), and the table of the keys has room for 16. The last key that is entered moves the others up by one place (0052D29C to 0052D2D6) and overwrites a part of the address that belongs to `A`. The key then calls a place in the middle of another function (0047E088, 0052DCF1), which reads from an invalid address (0052DD09). The `Attack` button works.

272. The `B` key does not give the orders that it stands for. The buttons `B Build`, `B Buy Upgd` and `B Disable` show this key (0052E0E2, 0052E430, 0052D430), and the README lists it for the three commands. The game handles the key before it asks for the keys of the unit (00482427 to 0048242C, 00482478 to 0048247D) and uses it to open and close the menu of the selected unit (0048249C to 004824E8).

273. The BACKSPACE key switches the display of the hit points on and off. CTRL with `H` gives the same character code, and the game does not ask whether CTRL is held down (00482CF4 to 00482D10).

274. The player's own name is overwritten by the name of a team. The preference menu shows the name of the team in the field for the name of the player (004E26E2 to 004E26FA), and `Done` stores the content of the field as the player's name, whether it was changed or not (004E34DA to 004E34E3). In the options of the scenario editor the field begins with the stock name of the team (0050105F to 00501075), so the player is called `Red Team` from then on.

275. A click on a square with several units does not reach all of them. Another click on the selected unit is meant to bring up the next one, but the search takes only the first unit of the square, and if this is a road, a bridge or another piece of ground cover, the old unit stays selected (004106AD, 004106CB to 004106E8). Outside of the player's own turn a click always selects the same unit again (004873A4 to 004873B5), and the units below a selected enemy unit cannot be reached at all (004878AD to 004878B7).

276. A unit can be selected although it has just gone into a transport or a building. The selection is carried out with a delay, and nobody asks whether the unit is still on the map (0048DAAA to 0048DAB8).

277. A click on a target sends the selected unit into the attack although it cannot hit the target. If a group is selected and one of its members has a target on the square, the leader gets the order as well, without a test of its own (004881F9 to 0048820A).

278. The panel of the selected unit still shows its old values after the unit was unable to fire. In turn based games the test whether the unit is the selected one compares the address of a list entry with the address of the unit (005346DE to 005346EA), so it never succeeds and the panel is not drawn again.

279. A button of the main panel can come back pressed or released without a reason after a menu was open. The states of the panel buttons are restored from the table of another group of buttons (004D6700 to 004D6716).

280. Four buttons of the spy camera panel are switched on and off by chance. For the eight cameras the panel asks whether the camera is in use. A wrong test (004D8CF4) makes it ask the same question for three other buttons and for the button that closes the panel, for which there is no camera, so it reads unrelated values of the player's data.

281. The buttons of a unit stay on the screen after it was ordered to clear a square. The function that starts the clearing does not remove them (00525CA0 to 00525FD5).

282. A message can crash the game when it opens. A window with a text of one page has no buttons for turning the pages, but it plays the sound of such a button for every key press code that it does not know (004B3DF8 to 004B3DFB). If a button of the main panel was pressed at the moment when the window opens, its code is still waiting in the input and the window reads the sound of a button that does not exist (00451F80).

283. The wrong message is shown when a unit leaves a transport. The text `Position tape and click inside it to begin building.` belongs to the construction of buildings, but it comes up for every unit that is chosen from the list of a transport (00458E1C).

284. A building site that was stopped one turn before its end shows `with 1 turns to completion`. The main screen and the report of the units put the number into the same text for all numbers (00486B55, 004ECA32).

285. The hidden planets have no name in some texts. In the description of a custom scenario (004A0419 to 004A042F) and in the window with the goals of a game (0047D730 to 0047D746) London, Berlin, Paris and Los Angeles are called `(null)` as long as the player has not reached the fourth campaign. The English Channel never gets its name there.

286. Several texts have mistakes: `Unable to load a saved game while remote play in progress.` has no verb (00595418), `%s does not respond. Terminating Connection.` has a capital letter in the middle (005AC328), and the `Stand Alone Missions` (00593D84) and the `Turn Based` games (0059B0AC) have lost their hyphens.

287. Changed rows of the upgrade menu are not always shown. The function that draws a row reads the lower edge of the area for the screen from a variable that was never set (00464943), so the area is too large, too small or empty.

288. The row with the total amount of a storage building shows a wrong number of symbols while the building is in stasis, disabled or being upgraded. The size of the symbols is taken over from the row above, and only the row of the cargo sets it (0048B313 to 0048B359, 0048B47D).

289. In games of the type Capture the Flag a unit that carries a flag cannot be recognized when the view is zoomed out. The symbol of the flag is left out when it does not fit into the frame of the unit (00466B4B, 00466B66), and nothing takes its place.

290. Units under a bridge cannot be seen on the minimap. The bridges are drawn like all other units (00467E34) and cover them. The release notes of v1.31 list the defect.

291. The terrain grid is open at the east and south edge of the map. The lines for the last column and the last row are drawn only if the loops reach them, and the loops end one step earlier (0047B6B3 to 0047B6D1, 0047B602, 0047B64D).

292. Waves on the water never move to the east or the south-east. The direction is calculated from six values (0048D233), while the pictures and tables exist for eight. A wave that turns left from the south suddenly runs to the north-west.

293. A wave changes its shape when it touches the left or the upper edge of the view. The first point of its picture is taken from the visible part and not from the whole wave (0048D887, 0048D924, 0048D92F).

294. The demonstration of the title screen never starts. The time that has passed is measured from the present moment (00497F5E), and the moments of the player's last inputs are determined but not stored (00497E68, 00497FAE, 004982A8). The saved games that it would play, files with the extension DMO, are missing too.

295. `Cancel` in the preference menu keeps a change of the enhanced graphics. The cases for restoring a switch exist only for the volumes and the sound (004E32E1 to 004E3373). The changed value stays in the settings and is used the next time when the menu is closed with `Done` (004E3571 to 004E3582).

296. A screenshot with ALT and `C` crashes the game if the file cannot be created. The result of opening the file is not tested (00478DC0) before the picture is written into it (00478E3D). It happens if the disk is full or the game folder is write protected.

297. A long value in MAX2.INI crashes the game. When the game replaces a value of 32 characters or more by a number, it copies the old value into a space of 32 characters without a limit (004E40E6 to 004E40F2). Files that the game writes have no such value, only a file that was edited by hand can have one.

298. A MAX2.INI with the line ends of Unix crashes the game at the start. The function that reads the numbers takes a carriage return, a comma or a space for the end of a value and copies everything before it into a space of 32 characters without a limit (004E3E68 to 004E3E81). If the lines end with a line feed alone, a value goes on into the next lines and overwrites the return address behind the 32 characters. The game itself never writes such a file, but an editor that saves line feeds alone, as is usual on Linux, is enough.

299. A value above 2 for `flag_time` in MAX2.INI crashes the game in the mode Capture the Flag. The text of the goal knows only the values 0 to 2 (004E23FE to 004E2407) and otherwise uses a number as the address of the text (004E246A).

300. The lowest part of the lists in the report window does not react to the mouse. The list is 430 pixels wide and 445 pixels high (004EA00D to 004EA012), but the test of a click uses the width for both directions (004EB292 to 004EB2C6). A click on the last 15 pixels of the list is ignored.

301. The amount of a mineral deposit cannot be changed in the scenario editor. A click with the brush is refused if one of the nine squares around the pointer contains a deposit, and the square under the pointer is one of the nine (00502BBA to 00502BE9). The function behind the click knows how to give an existing deposit a new amount (00505275 to 005052AE), but it never gets such a square. The deposit has to be removed and placed again.

302. Opening the options in the scenario editor can change the goal of a scenario. Loading a scenario stores its victory type only in the rule of the game, the settings keep the old one (00490589 to 004905FF). The options show the victory type of the settings, and `Done` copies it into the rule (004AC610 to 004AC61C). A scenario with the goal `Capture The Flag` that is loaded and saved again after a look at the options can have the goal of the last custom game.

303. The two buttons beside the small map carry no symbols. All pictures for them in MAX2.RES (MD5 hash: 8bcb36976a0b2ecf11a9929e8c92bedf), H1MN2XOF, H1MNFLOF, A1MN2XOF, A1MNFLOF and the others, show empty buttons. One doubles the size of the small map, the other one leaves only the armed units on it. The buttons also change places. On the panels at the left and the right of the screen the double size is the small button (0058E76A, 0058E784), on the panel of the full screen and on all Sheevat panels it is the large one (0058FF62, 0058FF7C, 00590B5E, 00590B78). The player has to try them out. Release v1.1 has pictures with symbols and the same order on all panels.

304. The flag base has no portrait and no shadow. The table of the units asks for the pictures P_FLAG_BASE and S_FLAG_BASE (0052C39E, 0052C3AC), but no resource file contains them. The panel does not look at the result of the loading (0047E256), so the scenario editor shows no picture when a flag base is selected.

305. Some sounds are missing. The Sheevat AWACS lands and takes off in silence, because the sounds ALNAWA19 and ALNAWA20 (005BEC9C, 005BECA4) are in none of the resource files. The same is true for the hit and the destruction of a tree, TREES15 and TREES16 (005BEDA4, 005BEDAC), and for the warning sound ERRDING that belongs to the message `This Unit Type Not Available!` (00454341, 00501309).

306. Music and speech can crackle. The decoder reads its file through a ring buffer. A request that goes past the end of the buffer is answered in two parts, and the second part is copied to the start of the destination again, over the first one (00415048). The total is counted (0041502D, 00415066), but the destination does not move. The first part is lost and the end of the destination keeps old data.

307. The music does not fade out. During the time for fading out only the sounds of units get a lower volume. The music keeps its full volume (0050A84C to 0050A862) and is cut off at the end of the time (0050A864 to 0050A870).

308. Of two interface sounds that are asked for at the same moment only one is heard. Sounds in the queue are compared by the kind of the unit sound (0050A3EB to 0050A3ED), and this value is zero for every sound of the interface. The second one only raises the volume of the first one (0050A539 to 0050A543). The sounds of two units of the same kind, for example two shots, become one sound at the place of the first unit as well.

309. The start of a piece of music or speech can be silent or contain a part of another file. The game has two players for files. The first part of a new sound buffer always comes from the second player (0045956A), even if the file was opened with the first one.

310. Music that is to be repeated stops at its end. The function that sets the number of repetitions compares the new number with itself, so the change is always zero (00415443 to 0041546D). The music of the main menu and of the end of a game runs out, and only then does the game notice it and open the file again (0050A669 to 0050A68F). There is a gap before the music goes on.

311. The file STATS.TXT (MD5 hash: d045f687a25dbe3c7101b05131043316) lists wrong values for 7 of the 99 units. The artillery turret takes 5 turns and 20 material, not 4 and 16. The Light Breeder uses 5 units of power, not 7, the Heavy Breeder 10, not 5, and the command unit 10, not 7. The EW pod has range 7, 1 shot and scan 4, the file says 0, 0 and 3. The Shock Tank has 14 hit points, 60 shields and range 0 instead of 12, 40 and 4. The incubator has attack 1, 1 shot and uses 5 units of power instead of 0, 0 and 3.

312. The game creates two named system objects at the start to find out whether it is running already. If another copy is found, the handle of the first object is not closed (0040F099 to 0040F23E). Windows closes it a moment later, as the program ends.

313. The function that loads the fonts does not close the font file if the table of the characters cannot be read completely (0040E29A to 0040E2A9). The first M.A.X. has the same defect. The fonts of the game are complete, so this is a latent defect only.

314. The built-in mouse pointer of the window library has 64 bytes (0058B2E8), but it is drawn as a picture of 8 by 8 pixels with two bytes each. The second half of the picture is foreign data. The game sets its own pointer before anything is shown.

315. A button that is missing in the list of its group is not deleted. The function ends before it releases the memory (004020EB, 004020FC, 00402133). Each time 124 bytes are lost.

316. The function that shows a window reads from the window before it tests whether the window was found (00403D87 to 00403D9F). The test comes too late to prevent a crash. No call with an unknown window was found.

317. The window library accepts a function that is to restore the screen at the end, but it never stores it (00402F50 to 00402FF4). It always calls its own one. The game passes exactly this function, so nothing is lost.

318. The screenshot function of the window library is only half converted to 16 bit colors. It steps through the screen with two bytes per pixel (004064BD, 004064D1), but writes one byte per pixel and a palette of 256 colors (004064C2, 00406387). The pictures would be useless. The game registers its own function instead (00490BA9).

319. The function that reads the palette back writes 768 bytes into a field of 256 bytes (005D3F48, 0040DE80 to 0040DEC4) and returns every color with a quarter of its brightness (0040DE66, 0040DE7D). It is called only when DirectDraw is set up for a second time (0040D738), which does not happen.

320. The library for the resource files contains a search table that cannot work. The test of the memory allocation is the wrong way round (00556EC4 to 00556EC6, 005571F5), and the loop that clears the tables of all files walks through the memory behind the first one (0055719D to 0055721B). The game never switches the table on (00556E60).

321. The library for the resource files can report its progress while it reads. With such a report function it reads past the end of an entry (0055445F), mixes up bytes and elements (0055441E to 00554501), copies data twice (005542B9 to 005542DF) and can run in circles on compressed data (005539A4 to 005539EE). The game never registers a report function (00556E48).

322. If memory runs out while the library builds a list of files, it releases an address four bytes behind the start of the list (00556D2F) and damages the memory of the program. A second function of this kind throws its list away whenever it was successful (00555F5D to 00555F85). Nothing calls the second one.

323. The library for sorted lists leaves one of the five function pointers of a new list unset (00565716 to 00565728) and reports success if a list could not be copied (00565BB3 to 00565BB5). The game uses neither the pointer nor the copy function.

324. The table that finds the nearest palette entry for every color is calculated from wrong distances. The weights of red and green are applied to the first distance only (0055B096 to 0055B0B0) and not to the steps that follow (0055B0BA to 0055B0F7), so a slightly worse color can win. The game builds the table only if `color.pal` cannot be read (00403108), and only simple frames and message boxes use it.

325. The function that sets a part of the palette overwrites memory if the last entry lies before the first one (0055A3DE to 0055A466). The function that puts a palette aside does not test whether it got the memory for it (0055B88D to 0055B8A4). The game calls neither of them.

326. The line of sight of a unit is calculated without a test of the unit's own position (004911CC, 004911E6). Only the squares around it are compared with the edges of the map (0049124B to 0049126E). A unit outside of the map would read and write foreign memory. No such unit is known.

327. A scroll bar and the buttons of the main screen are used without a test whether the memory for them was available (0045B9BD to 0045B9CB, 004D7E61, 004D7F48). If memory runs out, the game crashes in these places without an explanation.

328. The scrolling list divides by the number of its rows before it tests this number (00505A05 to 00505A0E). A list without rows would crash the game. All lists of the game have at least one row.

329. The function that formats texts reserves no room for the end mark of the text (0050D6DE to 0050D704). A text that has exactly the requested length writes one byte behind its buffer. The game asks for generous sizes, so this has not been seen.

330. The comparison of two references to objects calls them equal whenever both of them refer to something (00508314 to 0050832A). The objects themselves are not compared. The game uses the comparison only to test for an empty reference.

331. The packet of a private message in the lobby has a fixed size, and the text is put into it without a test of its length (004E61EB, 004E6216 to 004E6270). The message fits because it was cut before, see defect 46.

332. A network game without a name was to be called `MyGame`, but the game tests the address of the name field and not the text in it (004E7B47 to 004E7B4F, 004E7F7D to 004E7F89). Nobody notices it, because the setup screen puts the name of the player into an empty field (004A25D4 to 004A25F5).

333. The number of the remaining buildings is stored before the game tests whether a team takes part (0046DF1F to 0046DFB4). A team that does not play gets the number of the team before it. The status window leaves these teams out (00472146 to 0047214E).

334. In stand-alone mission 5 the game counts the prototypes that have reached the depot. For a prototype that is destroyed or belongs to another team it takes the answer of the one before it in the list (0046DB88 to 0046DBD6). The number can be too high until the lost unit has left the list.

335. The value of the units at the destination is calculated with 16 bits (0046D9EA to 0046D9F2). The values in the game stay far below the limit of 32,767.

336. The roll for the strategy of a computer player runs past the end of its table if no strategy is possible (0044A693 to 0044A6C5). This happens only if the player finds no place to land, and then the game takes the player out a moment later (0044AAB6 to 0044AADA).

337. A network game in real time sets its clock to a wrong remainder when it catches up (0053431E to 00534339). The clock gains or loses up to 40 milliseconds each time. The error does not add up.

338. When the network object is destroyed, it releases the memory of its list of connections instead of the connections (004B57CC to 004B5820). With more than one connection the same memory is released several times. The normal way out of the game empties the list first.

339. A unit that makes room for another one examines every direction twice (00524580 to 00524644). The result is the same, the work is done for nothing.

340. The function that draws the range circles compares the lower end of a circle with the left edge of the window instead of the upper edge (0045AE02 to 0045AE1E). Both edges are zero in the game, so nothing is missing on the screen.

341. The code for the sight of a Sheevat command unit runs on into the code for all other units (00493644 to 004936DD, 00493B47 to 00493B95). Its radar field is added twice and removed twice, and the search for new enemies is done twice.

342. Each visit to a chat room of MAX2.net loses the memory of the text field and of two pictures (0049BB66, 0049C043).

343. The edges of the fog are calculated with the height of the map where the width is needed (00476DCF, 00476E05, 004770AE, 00477141). On a map that is not square they would be wrong. All maps of the game are square.

344. Two assembler routines change a register of the processor that belongs to the calling code (00536949, 005379BD). The callers do not need its value at this moment (00403003 to 0040301D, 005217B1), so the game works only by luck.

345. The test whether an attacking unit is in range walks over all targets, but measures the distance to the same target each time (0041FE69 to 0041FE8D). The answer is right, the loop is useless.

346. A scroll bar without a range takes a value that was never set for the position of its knob (0045BD31). By luck the value is zero.

347. The function that opens a connection has no case for an unknown kind of connection (004E6E82 to 004E6ECF). It would take a small number for the address of a text and crash. The menus only pass the four known kinds.

348. A unit that comes back out of a full transport is reported to the computer player as loaded (00530B06 to 00530B32, 0043BBF0 to 0043BC00). The computer would forget this unit. It has not been seen that two units enter the last free place at the same time.

349. Every modem call and every display of the modem list loses the memory for the answers of Windows (004C9CEB to 004C9CF0, 004CC106 to 004CC137, 004CC7A2 to 004CC7AD).

350. The packets that answer a request for a draw and the one that ends the game as a draw do not set their own length (004D4B4E to 004D4B63, 004D4B78 to 004D4B8E, 004D4C4F to 004D4C58). They are sent with the length of the packet before them and carry up to some hundred bytes of old data. The receiver does not read them.

351. The report about a unit that differs between two computers looks up the names of both orders (004D144D, 004D1454), although it has just found that one of them does not exist (004D1289 to 004D129E). It prints random text or crashes. The comparison is a test function of the developers.

352. Two strategies of the computer players draw the number of their greenhouses from an empty range, so it is always 5 (0044243D, 0044AC61). The number is saved and loaded, but nothing uses it.

353. The scroll bar class forgets to delete its button (0045B9E4 to 0045BA0C, 0045C144 to 0045C16C). The first M.A.X. has the same defect. The bar that shows the loading of a map belongs to this class, so 66 bytes are lost with each game that is started or loaded.

354. The width and the height of animated mouse pointers are passed in the wrong order (004E191F to 004E1943). All animated pointers in MAX2.RES are square, so nobody notices.

355. If the mask for the water cannot be loaded, the old mask is released, but one of the two places that hold its address is not cleared (00477DFE to 00477E0E). The game loads a mask only into a water that it has just created and that has none yet, so the old address is never used.

356. Two functions that are to pass over objects without a number test the wrong field of the object (0049319E to 004931A9, 0049322A to 00493235). The test never applies. The calling functions have tested the right field already (005143D5 to 005143E4, 0052F625 to 0052F633).

357. The scenario editor does not drop the selection of a unit that is gone. The test before a file is loaded compares a single byte with the value 65,535 (00504EF0, 0050506D), and the two can never be equal.

358. Two of the three places where the movie player should wait for its clock do not wait (0055D7C7, 0055DFE0). The number that is compared has no sign, so the compiler has removed both loops. It would matter only while a movie is held, and the game never holds one.

359. The game contains a second kind of saved game, a text file, that cannot be reached. The test for CTRL+L in the main menu stands in a place where this key never arrives (004980A7 to 004980AE). The keys F1 and F2, which would switch between the kinds of files, are tested behind a comparison that excludes them (004FCEAF, 004FCF69, 004FD327). The code that reads the text file has defects of its own. It never sets the version of the file (005DFC84, 00518E38, 0051948E, 00519838), so parts of the units are ignored, and it reports errors with a random line number (0050F8D0 to 0050F969).

360. Units keep their references to other units that are destroyed or taken over (0052F50B, 00524129 to 0052414A, 005202F6 to 005202FD). The dead units stay in memory and are written into every saved game (005187BA to 005187ED) as long as a reference to them exists.

361. If the settings file disappears while the game is running, the game creates a new one that is write-protected (004E3BD7 to 004E3BE2). All later changes of the settings are lost.

362. The function that returns to an earlier order of a unit does not test whether the order still makes sense (0051B670 to 0051B6C8). A unit that has already left its carrier can get the order to leave it once more.

363. The setup of a custom game knows distances between mixed deposits for five amounts of raw material (004AC44E to 004AC45F, 004AC5E0), but the menu offers only three. The two smallest distances are never used.

364. The setup of a custom game writes eight settings that nothing reads (004AC32C to 004AC5CE): `raw_normal_low`, `raw_normal_high`, `raw_concentrate_diffusion`, `gold_normal_low`, `gold_normal_high`, `gold_concentrate_diffusion`, `min_resources` and `alien_unit_value`. They are sent to all players of a network game (004D0A74 to 004D0B8E) and are written to MAX2.INI. Changing them there has no effect.

365. Fifteen pictures are stored twice in MAX2.RES (MD5 hash: 8bcb36976a0b2ecf11a9929e8c92bedf). Three pairs are equal (`PRFDNE_D`, `ALNZOOM`, `SCNBUILD`). In the other twelve the second picture belongs to a different panel. The game takes the first one, which is the right one. Another 114 items of the file are never used.
