#!/usr/bin/perl
use strict;
use warnings;
use Socket qw(SOCK_DGRAM);
use IO::Select;
$| = 1;

# Field numbers match the shipped SOV41 sns_*.proto definitions.
sub bytes_field {
    my ($field, $value) = @_;
    die "probe field too long\n" if length($value) > 127;
    return pack('CC', $field << 3 | 2, length($value)) . $value;
}

sub varint {
    my ($input) = @_;
    my $value = 0;
    for (my $shift = 0; $shift <= 63; $shift += 7) {
        die "truncated varint\n" unless length($$input);
        my $byte = ord(substr($$input, 0, 1, ''));
        $value |= ($byte & 127) << $shift;
        return $value unless $byte & 128;
    }
    die "invalid varint\n";
}

sub fields {
    my ($input) = @_;
    my %fields;
    while (length($input)) {
        my $tag = varint(\$input);
        my ($field, $wire) = ($tag >> 3, $tag & 7);
        die "invalid field number\n" unless $field;
        if ($wire == 0) {
            push @{$fields{$field}}, [$wire, varint(\$input)];
            next;
        }
        my $size = $wire == 2 ? varint(\$input) : $wire == 1 ? 8 : $wire == 5 ? 4 : undef;
        die "invalid field type or length\n" unless defined $size && $size <= length($input);
        push @{$fields{$field}}, [$wire, substr($input, 0, $size, '')];
    }
    return \%fields;
}

sub send_request {
    my ($socket, $txn, $suid, $message, $payload) = @_;
    my $protobuf = bytes_field(1, $suid) . pack('CV', 0x15, $message)
        . bytes_field(3, pack('C4', 8, 1, 16, 0))
        . bytes_field(4, bytes_field(2, $payload));
    my $tlvs = pack('Cvv', 1, 2 + length($protobuf), length($protobuf)) . $protobuf;
    my $packet = pack('Cvvv', 0, $txn, 0x20, length($tlvs)) . $tlvs;
    my $sent = send($socket, $packet, 0);
    die "SSC send: $!\n" unless defined $sent && $sent == length($packet);
}

sub events {
    my ($socket, $selector, $deadline) = @_;
    my $remaining = $deadline - time();
    die "SSC receive timed out\n" unless $remaining > 0 && $selector->can_read($remaining);
    defined recv($socket, my $packet, 65535, 0) or die "SSC receive: $!\n";
    return if length($packet) < 7;
    my ($flag, $txn, $message, $size) = unpack('Cvvv', substr($packet, 0, 7, ''));
    die "invalid SSC datagram size\n" unless length($packet) == $size;
    while (length($packet)) {
        die "truncated QMI TLV\n" if length($packet) < 3;
        my ($type, $length) = unpack('Cv', substr($packet, 0, 3, ''));
        die "truncated QMI TLV value\n" if $length > length($packet);
        my $tlv = substr($packet, 0, $length, '');
        if ($flag == 2 && $message == 0x20 && $type == 2 && $length == 4) {
            my ($result, $error) = unpack('vv', $tlv);
            print "SSC response txn=$txn result=$result error=$error\n";
            die "SSC rejected request\n" if $result;
        }
        next unless $flag == 4 && ($message == 0x21 || $message == 0x22);
        # Report has a separate client ID and a length-prefixed protobuf payload.
        next unless $type == 2 && $length >= 2;
        my $payload_size = unpack('v', substr($tlv, 0, 2, ''));
        die "invalid SSC payload size\n" unless length($tlv) == $payload_size;
        return @{fields($tlv)->{2} // []};
    }
    return;
}

my ($node, $port, $sensor, $mode) = @ARGV;
die "usage: $0 node port data-type lookup|stream\n"
    unless defined $mode && $mode =~ /\A(?:lookup|stream)\z/
        && $sensor =~ /\A[a-z0-9_]{1,32}\z/ && $node =~ /\A\d+\z/ && $port =~ /\A\d+\z/;
my $af_qrtr = 42;
socket(my $socket, $af_qrtr, SOCK_DGRAM, 0) or die "QRTR socket: $!\n";
connect($socket, pack('S x2 L L', $af_qrtr, $node, $port)) or die "QRTR connect: $!\n";
my $selector = IO::Select->new($socket);

my $lookup_suid = pack('C', 9) . chr(0xab) x 8 . pack('C', 17) . chr(0xab) x 8;
send_request($socket, 1, $lookup_suid, 512, bytes_field(1, $sensor) . pack('CC', 24, 0));
my $lookup_deadline = time() + 5;
my $suid;
until (defined $suid) {
    for my $entry (events($socket, $selector, $lookup_deadline)) {
        my $event = fields($entry->[1]);
        my $id = unpack('V', $event->{1}[0][1]);
        next unless $id == 768;
        my $lookup = fields($event->{3}[0][1]);
        next unless $lookup->{1}[0][1] eq $sensor;
        my $ids = $lookup->{2} // [];
        print "$sensor SUID count=" . scalar(@$ids) . "\n";
        if ($mode eq 'lookup') {
            for my $id (@$ids) {
                print "$sensor SUID=" . unpack('H*', $id->[1]) . "\n";
            }
            exit 0;
        }
        die "$sensor has no SUID in the SLPI lookup response\n" unless @$ids;
        $suid = $ids->[0][1];
        print "$sensor SUID=" . unpack('H*', $suid) . "\n";
        last;
    }
}

my $on_change = $sensor eq 'ambient_light' || $sensor eq 'proximity';
my $sample_count = $on_change ? 1 : 8;
my $config_id = $on_change ? 514 : 513;
my $config = $on_change ? '' : pack('C f<', 13, 10);
send_request($socket, 2, $suid, $config_id, $config);
my $sample_deadline = time() + 8;
my $count = 0;
while ($count < $sample_count) {
    for my $entry (events($socket, $selector, $sample_deadline)) {
        my $event = fields($entry->[1]);
        my $id = unpack('V', $event->{1}[0][1]);
        my $sample = fields($event->{3}[0][1]);
        die "SSC streaming error $sample->{1}[0][1]\n" if $id == 130;
        my $timestamp = unpack('Q<', $event->{2}[0][1]);
        if ($sensor eq 'proximity') {
            next unless $id == 769 || $id == 1031;
            my $event_type = $sample->{1}[0][1];
            die "invalid proximity event\n" unless $event_type == 0 || $event_type == 1;
            printf "%s sample=%d ticks=%s status=%d state=%s raw_adc=%u\n",
                $sensor, ++$count, $timestamp, $sample->{3}[0][1],
                $event_type ? 'near' : 'far', $sample->{2}[0][1];
            last if $count == $sample_count;
            next;
        }
        next unless $id == 1025;
        my @values = map { unpack('f<*', $_->[1]) } @{$sample->{1} // []};
        my ($expected, $format) = $sensor eq 'pressure' ? (1, 'hpa=%.6f') :
            $sensor eq 'ambient_light' ? (2, 'lux=%.6f raw_adc=%.6f') :
            (3, 'xyz=%.6f %.6f %.6f');
        die "expected $expected sensor values\n" unless @values == $expected;
        printf "%s sample=%d ticks=%s status=%d $format\n",
            $sensor, ++$count, $timestamp, $sample->{2}[0][1], @values;
        last if $count == $sample_count;
    }
}
close($socket) or die "QRTR close: $!\n";
