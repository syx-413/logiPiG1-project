module harmonic(input sys_clk, inject, cs_n, sck, inout [3:0] qio,
                input flash_so, output flash_cs_n, flash_clk, flash_si);
    wire [23:0] jedec;
    wire id_done;
    wire [15:0] stored;
    wire [7:0] ticket;
    wire [3:0] status;
    wire has_record;
    reg save=0, managed=0;
    reg [15:0] request=0;
    flash_store store(sys_clk,flash_so,save,request,flash_cs_n,flash_clk,flash_si,
                      jedec,id_done,stored,has_record,status,ticket);
    wire effective_mode = !managed && has_record ? stored[4] : inject;
    // Peak 10000 counts. One phase step = 1/128 cycle.
    function signed [15:0] sine;
        input [6:0] phase;
        case (phase)
            7'd0: sine = 0;
            7'd1: sine = 491;
            7'd2: sine = 980;
            7'd3: sine = 1467;
            7'd4: sine = 1951;
            7'd5: sine = 2430;
            7'd6: sine = 2903;
            7'd7: sine = 3369;
            7'd8: sine = 3827;
            7'd9: sine = 4276;
            7'd10: sine = 4714;
            7'd11: sine = 5141;
            7'd12: sine = 5556;
            7'd13: sine = 5957;
            7'd14: sine = 6344;
            7'd15: sine = 6716;
            7'd16: sine = 7071;
            7'd17: sine = 7410;
            7'd18: sine = 7730;
            7'd19: sine = 8032;
            7'd20: sine = 8315;
            7'd21: sine = 8577;
            7'd22: sine = 8819;
            7'd23: sine = 9040;
            7'd24: sine = 9239;
            7'd25: sine = 9415;
            7'd26: sine = 9569;
            7'd27: sine = 9700;
            7'd28: sine = 9808;
            7'd29: sine = 9892;
            7'd30: sine = 9952;
            7'd31: sine = 9988;
            7'd32: sine = 10000;
            7'd33: sine = 9988;
            7'd34: sine = 9952;
            7'd35: sine = 9892;
            7'd36: sine = 9808;
            7'd37: sine = 9700;
            7'd38: sine = 9569;
            7'd39: sine = 9415;
            7'd40: sine = 9239;
            7'd41: sine = 9040;
            7'd42: sine = 8819;
            7'd43: sine = 8577;
            7'd44: sine = 8315;
            7'd45: sine = 8032;
            7'd46: sine = 7730;
            7'd47: sine = 7410;
            7'd48: sine = 7071;
            7'd49: sine = 6716;
            7'd50: sine = 6344;
            7'd51: sine = 5957;
            7'd52: sine = 5556;
            7'd53: sine = 5141;
            7'd54: sine = 4714;
            7'd55: sine = 4276;
            7'd56: sine = 3827;
            7'd57: sine = 3369;
            7'd58: sine = 2903;
            7'd59: sine = 2430;
            7'd60: sine = 1951;
            7'd61: sine = 1467;
            7'd62: sine = 980;
            7'd63: sine = 491;
            7'd64: sine = 0;
            7'd65: sine = -491;
            7'd66: sine = -980;
            7'd67: sine = -1467;
            7'd68: sine = -1951;
            7'd69: sine = -2430;
            7'd70: sine = -2903;
            7'd71: sine = -3369;
            7'd72: sine = -3827;
            7'd73: sine = -4276;
            7'd74: sine = -4714;
            7'd75: sine = -5141;
            7'd76: sine = -5556;
            7'd77: sine = -5957;
            7'd78: sine = -6344;
            7'd79: sine = -6716;
            7'd80: sine = -7071;
            7'd81: sine = -7410;
            7'd82: sine = -7730;
            7'd83: sine = -8032;
            7'd84: sine = -8315;
            7'd85: sine = -8577;
            7'd86: sine = -8819;
            7'd87: sine = -9040;
            7'd88: sine = -9239;
            7'd89: sine = -9415;
            7'd90: sine = -9569;
            7'd91: sine = -9700;
            7'd92: sine = -9808;
            7'd93: sine = -9892;
            7'd94: sine = -9952;
            7'd95: sine = -9988;
            7'd96: sine = -10000;
            7'd97: sine = -9988;
            7'd98: sine = -9952;
            7'd99: sine = -9892;
            7'd100: sine = -9808;
            7'd101: sine = -9700;
            7'd102: sine = -9569;
            7'd103: sine = -9415;
            7'd104: sine = -9239;
            7'd105: sine = -9040;
            7'd106: sine = -8819;
            7'd107: sine = -8577;
            7'd108: sine = -8315;
            7'd109: sine = -8032;
            7'd110: sine = -7730;
            7'd111: sine = -7410;
            7'd112: sine = -7071;
            7'd113: sine = -6716;
            7'd114: sine = -6344;
            7'd115: sine = -5957;
            7'd116: sine = -5556;
            7'd117: sine = -5141;
            7'd118: sine = -4714;
            7'd119: sine = -4276;
            7'd120: sine = -3827;
            7'd121: sine = -3369;
            7'd122: sine = -2903;
            7'd123: sine = -2430;
            7'd124: sine = -1951;
            7'd125: sine = -1467;
            7'd126: sine = -980;
            7'd127: sine = -491;
        endcase
    endfunction
    reg [2:0] cs = 7, clk = 0;
    reg [1:0] mode = 0;
    reg [13:0] divider = 0;
    reg [6:0] phase = 0;
    reg [15:0] samples [0:127];
    reg [15:0] checksum = 0;
    reg active = 0, ready = 0, level = 0;
    // Precompute the 5th harmonic to avoid a hardware divider.
    function signed [15:0] h5;
        input [6:0] phase;
        case (phase)
            7'd0: h5 = 0;
            7'd1: h5 = 486;
            7'd2: h5 = 943;
            7'd3: h5 = 1343;
            7'd4: h5 = 1663;
            7'd5: h5 = 1883;
            7'd6: h5 = 1990;
            7'd7: h5 = 1978;
            7'd8: h5 = 1848;
            7'd9: h5 = 1606;
            7'd10: h5 = 1269;
            7'd11: h5 = 855;
            7'd12: h5 = 390;
            7'd13: h5 = -98;
            7'd14: h5 = -581;
            7'd15: h5 = -1028;
            7'd16: h5 = -1414;
            7'd17: h5 = -1715;
            7'd18: h5 = -1914;
            7'd19: h5 = -1998;
            7'd20: h5 = -1962;
            7'd21: h5 = -1808;
            7'd22: h5 = -1546;
            7'd23: h5 = -1191;
            7'd24: h5 = -765;
            7'd25: h5 = -293;
            7'd26: h5 = 196;
            7'd27: h5 = 674;
            7'd28: h5 = 1111;
            7'd29: h5 = 1482;
            7'd30: h5 = 1764;
            7'd31: h5 = 1940;
            7'd32: h5 = 2000;
            7'd33: h5 = 1940;
            7'd34: h5 = 1764;
            7'd35: h5 = 1482;
            7'd36: h5 = 1111;
            7'd37: h5 = 674;
            7'd38: h5 = 196;
            7'd39: h5 = -293;
            7'd40: h5 = -765;
            7'd41: h5 = -1191;
            7'd42: h5 = -1546;
            7'd43: h5 = -1808;
            7'd44: h5 = -1962;
            7'd45: h5 = -1998;
            7'd46: h5 = -1914;
            7'd47: h5 = -1715;
            7'd48: h5 = -1414;
            7'd49: h5 = -1028;
            7'd50: h5 = -581;
            7'd51: h5 = -98;
            7'd52: h5 = 390;
            7'd53: h5 = 855;
            7'd54: h5 = 1269;
            7'd55: h5 = 1606;
            7'd56: h5 = 1848;
            7'd57: h5 = 1978;
            7'd58: h5 = 1990;
            7'd59: h5 = 1883;
            7'd60: h5 = 1663;
            7'd61: h5 = 1343;
            7'd62: h5 = 943;
            7'd63: h5 = 486;
            7'd64: h5 = 0;
            7'd65: h5 = -486;
            7'd66: h5 = -943;
            7'd67: h5 = -1343;
            7'd68: h5 = -1663;
            7'd69: h5 = -1883;
            7'd70: h5 = -1990;
            7'd71: h5 = -1978;
            7'd72: h5 = -1848;
            7'd73: h5 = -1606;
            7'd74: h5 = -1269;
            7'd75: h5 = -855;
            7'd76: h5 = -390;
            7'd77: h5 = 98;
            7'd78: h5 = 581;
            7'd79: h5 = 1028;
            7'd80: h5 = 1414;
            7'd81: h5 = 1715;
            7'd82: h5 = 1914;
            7'd83: h5 = 1998;
            7'd84: h5 = 1962;
            7'd85: h5 = 1808;
            7'd86: h5 = 1546;
            7'd87: h5 = 1191;
            7'd88: h5 = 765;
            7'd89: h5 = 293;
            7'd90: h5 = -196;
            7'd91: h5 = -674;
            7'd92: h5 = -1111;
            7'd93: h5 = -1482;
            7'd94: h5 = -1764;
            7'd95: h5 = -1940;
            7'd96: h5 = -2000;
            7'd97: h5 = -1940;
            7'd98: h5 = -1764;
            7'd99: h5 = -1482;
            7'd100: h5 = -1111;
            7'd101: h5 = -674;
            7'd102: h5 = -196;
            7'd103: h5 = 293;
            7'd104: h5 = 765;
            7'd105: h5 = 1191;
            7'd106: h5 = 1546;
            7'd107: h5 = 1808;
            7'd108: h5 = 1962;
            7'd109: h5 = 1998;
            7'd110: h5 = 1914;
            7'd111: h5 = 1715;
            7'd112: h5 = 1414;
            7'd113: h5 = 1028;
            7'd114: h5 = 581;
            7'd115: h5 = 98;
            7'd116: h5 = -390;
            7'd117: h5 = -855;
            7'd118: h5 = -1269;
            7'd119: h5 = -1606;
            7'd120: h5 = -1848;
            7'd121: h5 = -1978;
            7'd122: h5 = -1990;
            7'd123: h5 = -1883;
            7'd124: h5 = -1663;
            7'd125: h5 = -1343;
            7'd126: h5 = -943;
            7'd127: h5 = -486;
        endcase
    endfunction
    reg signed [15:0] fundamental, fifth;
    always @(posedge sys_clk) begin
        fundamental <= sine(phase);
        fifth <= h5(phase);
    end
    wire signed [15:0] sample = fundamental + (level ? fifth : 0);
    // 50 MHz * 2 / 15625 = 6400 Hz. Hold a complete frame until CS rises.
    always @(posedge sys_clk) begin
        cs <= {cs[1:0], cs_n};
        clk <= {clk[1:0], sck};
        mode <= {mode[0], effective_mode};
        if (cs[2:1] == 2'b01) ready <= 0;
        if (cs[2] && ready && level != mode[1]) ready <= 0;
        if (divider >= 15623) begin
            divider <= divider - 15623;
            phase <= phase + 1'b1;
            if (phase == 0 && !ready && cs[2]) begin
                level <= mode[1];
                samples[0] <= 0;
                checksum <= 0;
                active <= 1;
            end else if (active) begin
                samples[phase] <= sample;
                checksum <= {checksum[14:0], checksum[15]} ^ sample;
                if (phase == 127) begin
                    active <= 0;
                    ready <= 1;
                end
            end
        end else divider <= divider + 2;
    end

    // Mode 0. Latch validity at CS falling edge, advance on SCK falling.
    reg valid = 0;
    reg [11:0] index = 0;
    // eSpi V3 wire order: E5 + four turnaround cycles + little-endian words.
    reg qread=0, qwrite=0;
    wire [11:0] quad_pos = index - 12;
    wire [7:0] word_no = qread ? quad_pos[9:2] : index[11:4];
    reg [15:0] data;
    always @(posedge sys_clk) begin
        if (cs[2]) begin
            index <= 0;
            valid <= ready;
        end else if (clk[2:1] == 2'b10) index <= index + 1'b1;
    end
    reg [15:0] fetched;
    always @(posedge sys_clk) fetched <= samples[word_no[6:0] - 7'd2];
    always @* begin
        case (word_no)
            0: data = 16'hA55A;
            1: data = {15'b0, level};
            130: data = checksum;
            131: data = 16'h5AA5;
            132: data = {id_done ? 8'h9F : 8'h00, jedec[23:16]};
            133: data = jedec[15:0];
            default: data = fetched;
        endcase
    end
    // Separate 80-bit command. Sample MOSI on synchronized rising edges.
    // The response describes state before this request. Poll until ticket changes.
    reg [3:0] input_meta=0, input_sync=0;
    wire din = input_sync[0];
    reg [11:0] nibbles=0;
    wire [15:0] quad_word={nibbles[3:0],input_sync,nibbles[11:4]};
    reg [79:0] command=0;
    reg [12:0] received=0;
    reg control=0;
    reg [63:0] reply=0;
    wire [15:0] flags={ticket,3'b100,has_record,status};
    always @(posedge sys_clk) begin
        input_meta<=qio; input_sync<=input_meta;
        save<=0;
        if (cs[2:1]==2'b01) begin
            if (((received==80 && !qwrite && !qread) || (qwrite && received==28)) && command[79:64]==16'hc35a &&
                command[31:16]==~command[47:32] && command[15:0]==16'h5ac3) begin
                if (command[63:48]==16'h53ac) begin
                    request<=command[47:32];
                    save<=1;
                end
                if (command[63:48]==16'h5244) managed<=1;
            end
        end
        if (cs[2]) begin received<=0; control<=0; qread<=0; qwrite<=0; end
        else if (clk[2:1]==2'b01) begin
            if (received==7) begin
                qread <= {command[6:0],din}==8'he5;
                qwrite <= {command[6:0],din}==8'h64;
            end
            if (qwrite) begin
                nibbles<={nibbles[7:0],input_sync};
                if (received[1:0]==3) command<={command[63:0],quad_word};
            end else if (!qread && received<80) command<={command[78:0],din};
            if (received<81) received<=received+1'b1;
            if (!qread && !qwrite && received==15 && {command[14:0],din}==16'hc35a) begin
                control<=1;
                reply<={16'hda7a,flags,stored,16'hda7a ^ flags ^ stored};
            end
        end
    end
    wire serial_bit = (control && index>=16) ? reply[12'd79-index] :
                      valid && data[15-index[3:0]];
    // BEEF -> E,F,B,E. Keep every lane high-Z during turnaround and writes.
    wire [3:0] nibble = data[{quad_pos[1],~quad_pos[0],2'b00} +: 4];
    wire drive_quad = qread && index>=12 && index<548;
    wire drive_single = !qread && !qwrite;
    wire [3:0] dqout = valid ? nibble : 4'b0;
    assign qio[0] = !cs_n && drive_quad ? dqout[0] : 1'bz;
    assign qio[1] = !cs_n && (drive_single || drive_quad) ?
                    (drive_quad ? dqout[1] : serial_bit) : 1'bz;
    assign qio[2] = !cs_n && drive_quad ? dqout[2] : 1'bz;
    assign qio[3] = !cs_n && drive_quad ? dqout[3] : 1'bz;
endmodule
